#include "backend.h"
#include "autostart.h"
#include "chain.h"

#include <QCoreApplication>
#include <QDir>
#include <QSaveFile>
#include <QStandardPaths>
#include <csignal>
#include <sys/prctl.h>

// Every helper process dies with Hush, even if Hush is killed, so a crash
// never leaves a stray filter chain or loopback behind.
static void tieToParent(QProcess &process)
{
    process.setChildProcessModifier([] { ::prctl(PR_SET_PDEATHSIG, SIGTERM); });
}

static void terminate(QProcess &process)
{
    if (process.state() == QProcess::NotRunning)
        return;
    process.terminate();
    if (!process.waitForFinished(1500)) {
        process.kill();
        process.waitForFinished(500);
    }
}

// ---- Meter ---------------------------------------------------------------

Meter::Meter(QObject *parent) : QObject(parent)
{
    tieToParent(m_process);
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &Meter::read);
    // Falls back to silence when the stream stops sending.
    m_decay.setInterval(50);
    connect(&m_decay, &QTimer::timeout, this, [this] { setLevel(m_level * 0.8 < 0.01 ? 0 : m_level * 0.8); });
}

Meter::~Meter() { stop(); }

void Meter::start(const QString &target)
{
    stop();
    m_process.start("pw-record", {
        "--target", target, "--rate", "16000", "--channels", "1", "--format", "f32",
        "--latency", "30ms", "--raw",
        // Never wander to another microphone if this one goes away.
        "-P", "{ node.name = \"hush_meter\" media.name = \"Hush level meter\" "
              "node.dont-reconnect = true node.dont-fallback = true }",
        "-"});
    m_decay.start();
}

void Meter::stop()
{
    m_decay.stop();
    terminate(m_process);
    m_pending.clear();
    setLevel(0);
}

void Meter::read()
{
    m_pending += m_process.readAllStandardOutput();
    const qsizetype whole = m_pending.size() / qsizetype(sizeof(float)) * qsizetype(sizeof(float));
    if (whole == 0)
        return;
    const double fresh = Chain::level(reinterpret_cast<const float *>(m_pending.constData()), whole / sizeof(float));
    m_pending.remove(0, whole);
    // Rise at once, fall gently, the way level meters read.
    setLevel(std::max(fresh, m_level * 0.8));
}

void Meter::setLevel(double level)
{
    if (qFuzzyCompare(level + 1, m_level + 1))
        return;
    m_level = level;
    emit levelChanged();
}

// ---- Backend -------------------------------------------------------------

Backend::Backend(QObject *parent)
    : QObject(parent), m_settings("hush", "hush")
{
    m_microphone = m_settings.value("microphone").toString();
    // DeepFilterNet sounds best, so it's the default whenever it's installed.
    m_engine = m_settings.value("engine").toString();
    if (!Chain::engines().contains(m_engine))
        m_engine = Chain::findPlugin(Chain::DeepFilter).isEmpty() ? Chain::RNNoise : Chain::DeepFilter;
    m_strength = qBound(0, m_settings.value("strength", 70).toInt(), 100);
    m_highpass = m_settings.value("highpass", true).toBool();
    m_boost = qBound(0, m_settings.value("boost", 0).toInt(), 24);
    m_keepRunning = m_settings.value("keepRunning", true).toBool();

    tieToParent(m_chain);
    tieToParent(m_loopback);

    connect(&m_chain, &QProcess::finished, this, [this] {
        if (m_stopping)
            return;
        // PipeWire exiting by itself means the chain couldn't run.
        const QString detail = QString::fromUtf8(m_chain.readAllStandardError()).trimmed().section('\n', -3);
        stopChain();
        setError(tr("The noise filter stopped unexpectedly.") + (detail.isEmpty() ? QString() : "\n" + detail));
    });
    connect(&m_chain, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            stopChain();
            setError(tr("Couldn't run pipewire. Is PipeWire installed?"));
        }
    });
    connect(&m_loopback, &QProcess::finished, this, [this] {
        if (m_listening) {
            m_listening = false;
            emit listeningChanged();
        }
    });

    m_liveDebounce.setSingleShot(true);
    m_liveDebounce.setInterval(120);
    connect(&m_liveDebounce, &QTimer::timeout, this, &Backend::applyLive);

    m_defaultPoll.setInterval(2000);
    connect(&m_defaultPoll, &QTimer::timeout, this, &Backend::pollDefault);

    // The Hush Microphone takes a moment to appear after PipeWire starts.
    m_meterDelay.setSingleShot(true);
    m_meterDelay.setInterval(600);
    connect(&m_meterDelay, &QTimer::timeout, this, &Backend::updateMeters);

    if (Chain::findPlugin(Chain::DeepFilter).isEmpty() && Chain::findPlugin(Chain::RNNoise).isEmpty())
        setError(tr("No noise remover is installed. Install one with: omarchy-pkg-add deepfilternet-ladspa"));

    refreshMicrophones();
}

Backend::~Backend()
{
    shutdown();
    for (auto *process : findChildren<QProcess *>(Qt::FindDirectChildrenOnly))
        if (process != &m_chain && process != &m_loopback)
            process->waitForFinished(1000);
}

// The meters record from both microphones, which keeps the real one open and
// the engine working even when no app uses the Hush Microphone. So they only
// run while someone is looking at them.
void Backend::updateMeters()
{
    if (m_active && m_metering) {
        if (!m_meterDelay.isActive()) {
            m_inputMeter.start(m_microphone);
            m_outputMeter.start(Chain::NodeName);
        }
    } else {
        m_meterDelay.stop();
        m_inputMeter.stop();
        m_outputMeter.stop();
    }
}

void Backend::setMetering(bool metering)
{
    if (metering == m_metering)
        return;
    m_metering = metering;
    emit meteringChanged();
    updateMeters();
}

void Backend::setKeepRunning(bool keep)
{
    if (keep == m_keepRunning)
        return;
    m_keepRunning = keep;
    m_settings.setValue("keepRunning", keep);
    emit keepRunningChanged();
}

bool Backend::startAtLogin() const
{
    return Autostart::enabled();
}

void Backend::setStartAtLogin(bool start)
{
    if (start == startAtLogin())
        return;
    if (!Autostart::setEnabled(start))
        setError(tr("Couldn't change %1").arg(Autostart::path()));
    emit startAtLoginChanged();
}

QString Backend::virtualName() const { return tr("Hush Microphone"); }

void Backend::run(const QString &program, const QStringList &arguments,
                  std::function<void(int, const QByteArray &, const QByteArray &)> done)
{
    auto *process = new QProcess(this);
    connect(process, &QProcess::finished, this, [process, done](int code) {
        if (done)
            done(code, process->readAllStandardOutput(), process->readAllStandardError());
        process->deleteLater();
    });
    connect(process, &QProcess::errorOccurred, this, [process, done](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        if (done)
            done(-1, {}, {});
        process->deleteLater();
    });
    process->start(program, arguments);
}

void Backend::refreshMicrophones()
{
    run("pactl", {"-f", "json", "list", "sources"}, [this](int code, const QByteArray &out, const QByteArray &) {
        if (code != 0) {
            setError(tr("Couldn't list microphones. Is PipeWire running?"));
            return;
        }
        m_microphones = Chain::parseMicrophones(out);
        emit microphonesChanged();

        // Keep a saved choice even while it's unplugged: the filter waits for
        // it, so a headset plugged in after login still gets cleaned. With no
        // choice yet, prefer a USB headset or mic over the onboard input,
        // which is usually the noisy one.
        bool present = false;
        for (const auto &m : m_microphones)
            present |= m.toMap().value("name").toString() == m_microphone;
        const bool saved = !m_settings.value("microphone").toString().isEmpty();
        if (!present && !saved && !m_microphones.isEmpty()) {
            QString pick = m_microphones.first().toMap().value("name").toString();
            for (const auto &m : m_microphones)
                if (m.toMap().value("name").toString().contains("usb")) {
                    pick = m.toMap().value("name").toString();
                    break;
                }
            // Only remember a choice the user made.
            m_microphone = pick;
            emit microphoneChanged();
        }
        if (m_microphones.isEmpty() && m_microphone.isEmpty())
            setError(tr("No microphone found. Plug one in and press R."));
        m_listed = true;
        if (m_pendingStart) {
            m_pendingStart = false;
            startChain();
        }
    });
}

void Backend::setMicrophone(const QString &name)
{
    if (name == m_microphone || name.isEmpty())
        return;
    m_microphone = name;
    m_settings.setValue("microphone", name);
    emit microphoneChanged();
    // A different source needs a new chain; strength and rumble don't. The
    // default microphone points at hush_mic by name, so it survives this.
    if (m_active)
        restartChain();
}

// Replaces the running chain without handing back the default microphone:
// it points at hush_mic by name, which is back a moment later.
void Backend::restartChain()
{
    const bool wasListening = m_listening;
    m_stopping = true;
    m_meterDelay.stop();
    m_inputMeter.stop();
    m_outputMeter.stop();
    terminate(m_loopback);
    terminate(m_chain);
    m_stopping = false;
    m_active = false;
    startChain();
    if (wasListening && m_active)
        QTimer::singleShot(700, this, &Backend::toggleListening);
    if (!m_active)
        emit activeChanged();
}

QVariantList Backend::engines() const
{
    QVariantList result;
    for (const auto &id : Chain::engines()) {
        const bool deep = id == Chain::DeepFilter;
        result.append(QVariantMap{
            {"id", id},
            {"name", deep ? QStringLiteral("DeepFilterNet") : QStringLiteral("RNNoise")},
            {"detail", deep ? tr("Best quality. A deep-learning model, closest to NVIDIA Broadcast.")
                            : tr("Lightest on the CPU, with the lowest delay.")},
            {"installed", !Chain::findPlugin(id).isEmpty()},
            {"package", Chain::packageName(id)},
        });
    }
    return result;
}

void Backend::refreshEngines()
{
    emit enginesChanged();
}

void Backend::setEngine(const QString &engine)
{
    if (engine == m_engine || !Chain::engines().contains(engine))
        return;
    m_engine = engine;
    m_settings.setValue("engine", engine);
    emit engineChanged();
    // The engines are different graphs, so switching needs a new chain.
    if (m_active)
        restartChain();
}

void Backend::setStrength(int strength)
{
    strength = qBound(0, strength, 100);
    if (strength == m_strength)
        return;
    m_strength = strength;
    m_settings.setValue("strength", strength);
    emit strengthChanged();
    if (m_active)
        m_liveDebounce.start();
}

void Backend::setBoost(int boostDb)
{
    boostDb = qBound(0, boostDb, 24);
    if (boostDb == m_boost)
        return;
    m_boost = boostDb;
    m_settings.setValue("boost", boostDb);
    emit boostChanged();
    if (m_active)
        m_liveDebounce.start();
}

void Backend::setHighpass(bool enabled)
{
    if (enabled == m_highpass)
        return;
    m_highpass = enabled;
    m_settings.setValue("highpass", enabled);
    emit highpassChanged();
    if (m_active)
        m_liveDebounce.start();
}

void Backend::applyLive()
{
    run("pw-cli", Chain::liveParams(m_engine, m_strength, m_highpass, m_boost), [this](int code, const QByteArray &, const QByteArray &err) {
        if (code != 0)
            setError(tr("Couldn't update the noise filter: %1").arg(QString::fromUtf8(err).trimmed()));
    });
}

void Backend::toggle() { setActive(!m_active); }

void Backend::setActive(bool active)
{
    if (active == m_active)
        return;
    if (active)
        startChain();
    else
        stopChain();
}

void Backend::startChain()
{
    if (Chain::findPlugin(m_engine).isEmpty()) {
        setError(tr("%1 isn't installed. Install it with: omarchy-pkg-add %2")
                     .arg(m_engine == Chain::DeepFilter ? "DeepFilterNet" : "RNNoise", Chain::packageName(m_engine)));
        return;
    }
    if (m_microphone.isEmpty() && !m_listed) {
        // Started before the microphones were listed (at login); go on once
        // they are.
        m_pendingStart = true;
        return;
    }
    if (m_microphone.isEmpty()) {
        setError(tr("Pick a microphone first."));
        return;
    }

    // The config lives in the runtime directory: it's rewritten on every
    // start, so there is nothing in it worth keeping across boots.
    const QString directory = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/hush";
    QDir().mkpath(directory);
    QSaveFile file(directory + "/hush.conf");
    if (!file.open(QIODevice::WriteOnly) || file.write(Chain::config(m_engine, m_microphone, m_strength, m_highpass, m_boost)) < 0
        || !file.commit()) {
        setError(tr("Couldn't write %1").arg(file.fileName()));
        return;
    }

    // What Hush last ran on is what it uses at login, even if that device
    // isn't plugged in yet then.
    m_settings.setValue("microphone", m_microphone);

    clearError();
    m_chain.start("pipewire", {"-c", file.fileName()});
    m_active = true;
    emit activeChanged();
    m_meterDelay.start();
    m_defaultPoll.start();
    pollDefault();
}

void Backend::stopChain()
{
    m_pendingStart = false;
    m_meterDelay.stop();
    m_liveDebounce.stop();
    m_defaultPoll.stop();
    m_inputMeter.stop();
    m_outputMeter.stop();
    terminate(m_loopback);
    restoreDefault();
    m_stopping = true;
    terminate(m_chain);
    m_stopping = false;
    setIsDefault(false);
    if (m_active) {
        m_active = false;
        emit activeChanged();
    }
}

void Backend::pollDefault()
{
    run("pactl", {"get-default-source"}, [this](int code, const QByteArray &out, const QByteArray &) {
        if (code == 0)
            setIsDefault(m_active && out.trimmed() == Chain::NodeName.toUtf8());
    });
}

void Backend::toggleDefault()
{
    if (!m_active)
        return;
    if (m_isDefault) {
        restoreDefault();
        setIsDefault(false);
        return;
    }
    // Remember what the default was so turning Hush off hands it back.
    run("pactl", {"get-default-source"}, [this](int code, const QByteArray &out, const QByteArray &) {
        const QString previous = QString::fromUtf8(out).trimmed();
        if (code == 0 && !previous.isEmpty() && previous != Chain::NodeName)
            m_settings.setValue("previousDefault", previous);
        run("pactl", {"set-default-source", Chain::NodeName}, [this](int code, const QByteArray &, const QByteArray &err) {
            if (code != 0)
                setError(tr("Couldn't make Hush the default microphone: %1").arg(QString::fromUtf8(err).trimmed()));
            pollDefault();
        });
    });
}

// Synchronous, because it also runs on quit after the event loop is gone.
void Backend::restoreDefault()
{
    const QString previous = m_settings.value("previousDefault").toString();
    if (previous.isEmpty())
        return;
    QProcess current;
    current.start("pactl", {"get-default-source"});
    current.waitForFinished(1000);
    if (current.readAllStandardOutput().trimmed() == Chain::NodeName.toUtf8()) {
        QProcess set;
        set.start("pactl", {"set-default-source", previous});
        set.waitForFinished(1000);
    }
    m_settings.remove("previousDefault");
    m_settings.sync();
}

void Backend::toggleListening()
{
    if (m_listening) {
        terminate(m_loopback);
        m_listening = false;
        emit listeningChanged();
        return;
    }
    if (!m_active)
        return;
    // Plays the cleaned microphone back on the default output, so you can
    // hear what others will hear. Use headphones, or it will feed back.
    m_loopback.start("pw-loopback", {
        "-n", "hush_listen", "-C", Chain::NodeName, "-c", "1", "-m", "[ MONO ]",
        "-i", "{ node.dont-reconnect = true node.dont-fallback = true }"});
    m_listening = true;
    emit listeningChanged();
}

void Backend::quit()
{
    QCoreApplication::exit(0);
}

void Backend::shutdown()
{
    if (m_active)
        stopChain();
}

void Backend::setError(const QString &error)
{
    if (error == m_error)
        return;
    m_error = error;
    emit errorChanged();
}

void Backend::clearError() { setError({}); }

void Backend::setIsDefault(bool value)
{
    if (value == m_isDefault)
        return;
    m_isDefault = value;
    emit isDefaultChanged();
}
