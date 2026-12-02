#pragma once

#include <QObject>
#include <QProcess>
#include <QSettings>
#include <QTimer>
#include <QVariantList>
#include <functional>

// Shows one PipeWire stream's level by reading it through pw-record. Only
// runs while Hush is on, so the app never opens a microphone on its own.
class Meter : public QObject {
    Q_OBJECT
    Q_PROPERTY(double level READ level NOTIFY levelChanged)

public:
    explicit Meter(QObject *parent = nullptr);
    ~Meter() override;

    double level() const { return m_level; }
    void start(const QString &target);
    void stop();

signals:
    void levelChanged();

private:
    void read();
    void setLevel(double level);

    QProcess m_process;
    QByteArray m_pending;
    QTimer m_decay;
    double m_level = 0;
};

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList microphones READ microphones NOTIFY microphonesChanged)
    Q_PROPERTY(QString microphone READ microphone WRITE setMicrophone NOTIFY microphoneChanged)
    Q_PROPERTY(QVariantList engines READ engines NOTIFY enginesChanged)
    Q_PROPERTY(QString engine READ engine WRITE setEngine NOTIFY engineChanged)
    Q_PROPERTY(int strength READ strength WRITE setStrength NOTIFY strengthChanged)
    Q_PROPERTY(int boost READ boost WRITE setBoost NOTIFY boostChanged)
    Q_PROPERTY(bool highpass READ highpass WRITE setHighpass NOTIFY highpassChanged)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(bool isDefault READ isDefault NOTIFY isDefaultChanged)
    Q_PROPERTY(bool listening READ listening NOTIFY listeningChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(Meter *inputMeter READ inputMeter CONSTANT)
    Q_PROPERTY(Meter *outputMeter READ outputMeter CONSTANT)
    Q_PROPERTY(QString virtualName READ virtualName CONSTANT)
    Q_PROPERTY(bool keepRunning READ keepRunning WRITE setKeepRunning NOTIFY keepRunningChanged)
    Q_PROPERTY(bool startAtLogin READ startAtLogin WRITE setStartAtLogin NOTIFY startAtLoginChanged)
    // Set by the window while it's visible; meters only run then.
    Q_PROPERTY(bool metering READ metering WRITE setMetering NOTIFY meteringChanged)

public:
    explicit Backend(QObject *parent = nullptr);
    ~Backend() override;

    QVariantList microphones() const { return m_microphones; }
    QString microphone() const { return m_microphone; }
    QVariantList engines() const;
    QString engine() const { return m_engine; }
    void setEngine(const QString &engine);
    int strength() const { return m_strength; }
    int boost() const { return m_boost; }
    void setBoost(int boostDb);
    bool highpass() const { return m_highpass; }
    bool active() const { return m_active; }
    bool isDefault() const { return m_isDefault; }
    bool listening() const { return m_listening; }
    QString error() const { return m_error; }
    Meter *inputMeter() { return &m_inputMeter; }
    Meter *outputMeter() { return &m_outputMeter; }
    QString virtualName() const;

    bool keepRunning() const { return m_keepRunning; }
    void setKeepRunning(bool keep);
    bool startAtLogin() const;
    void setStartAtLogin(bool start);
    bool metering() const { return m_metering; }
    void setMetering(bool metering);

    void setMicrophone(const QString &name);
    void setStrength(int strength);
    void setHighpass(bool enabled);

    Q_INVOKABLE void refreshMicrophones();
    // Looks for engines again, for after installing one.
    Q_INVOKABLE void refreshEngines();
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void setActive(bool active);
    Q_INVOKABLE void toggleDefault();
    Q_INVOKABLE void toggleListening();
    Q_INVOKABLE void clearError();

    // Stops the filter chain and hands the default microphone back; run on quit.
    Q_INVOKABLE void shutdown();

    // Leaves the event loop without asking the window to close first: with
    // background mode on, the window answers a close by hiding, which would
    // otherwise cancel the quit.
    Q_INVOKABLE void quit();

signals:
    void microphonesChanged();
    void microphoneChanged();
    void enginesChanged();
    void engineChanged();
    void strengthChanged();
    void boostChanged();
    void highpassChanged();
    void activeChanged();
    void isDefaultChanged();
    void listeningChanged();
    void errorChanged();
    void keepRunningChanged();
    void startAtLoginChanged();
    void meteringChanged();

private:
    void startChain();
    void updateMeters();
    void restartChain();
    void stopChain();
    void applyLive();
    void pollDefault();
    void restoreDefault();
    void setError(const QString &error);
    void setIsDefault(bool value);
    void run(const QString &program, const QStringList &arguments,
             std::function<void(int, const QByteArray &, const QByteArray &)> done = {});

    QSettings m_settings;
    QVariantList m_microphones;
    QString m_microphone;
    QString m_engine;
    int m_strength = 70;
    bool m_highpass = true;
    int m_boost = 0;
    bool m_active = false;
    bool m_isDefault = false;
    bool m_listening = false;
    bool m_stopping = false;
    bool m_keepRunning = true;
    bool m_metering = false;
    bool m_listed = false;
    bool m_pendingStart = false;
    QString m_error;

    QProcess m_chain;
    QProcess m_loopback;
    Meter m_inputMeter, m_outputMeter;
    QTimer m_liveDebounce, m_defaultPoll, m_meterDelay;
};
