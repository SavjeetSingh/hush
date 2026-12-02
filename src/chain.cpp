#include "chain.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtGlobal>
#include <cmath>

namespace Chain {

QStringList engines()
{
    return {DeepFilter, RNNoise};
}

QString pluginFile(const QString &engine)
{
    return engine == DeepFilter ? "libdeep_filter_ladspa.so" : "librnnoise_ladspa.so";
}

QString packageName(const QString &engine)
{
    return engine == DeepFilter ? "deepfilternet-ladspa" : "noise-suppression-for-voice";
}

QString findPlugin(const QString &engine, const QStringList &searchPath)
{
    QStringList directories = searchPath;
    if (directories.isEmpty()) {
        directories = qEnvironmentVariable("LADSPA_PATH").split(':', Qt::SkipEmptyParts);
        directories << "/usr/lib/ladspa" << "/usr/lib64/ladspa" << "/usr/local/lib/ladspa";
    }
    for (const auto &directory : directories) {
        const QString path = directory + "/" + pluginFile(engine);
        if (QFileInfo::exists(path))
            return path;
    }
    return {};
}

QVariantList parseMicrophones(const QByteArray &pactlJson)
{
    QVariantList result;
    const QJsonArray sources = QJsonDocument::fromJson(pactlJson).array();
    for (const auto &value : sources) {
        const QJsonObject source = value.toObject();
        const QJsonObject properties = source.value("properties").toObject();
        // Hardware sources carry device.class "sound"; monitors say "monitor"
        // and filter chains (Hush, Omarchy's Mic FX) carry none.
        if (properties.value("media.class").toString() != "Audio/Source"
            || properties.value("device.class").toString() != "sound")
            continue;
        const QString name = source.value("name").toString();
        if (name.isEmpty() || name == NodeName)
            continue;
        QString description = source.value("description").toString();
        if (description.isEmpty())
            description = name;
        result.append(QVariantMap{{"name", name}, {"description", description}});
    }
    return result;
}

int vadThreshold(int strength)
{
    return qRound(qBound(0, strength, 100) * 0.95);
}

int attenuationLimit(int strength)
{
    return qRound(6 + qBound(0, strength, 100) * 0.94);
}

double boostGain(int boostDb)
{
    return std::pow(10.0, qBound(0, boostDb, 24) / 20.0);
}

double highpassFrequency(bool enabled)
{
    return enabled ? 80.0 : 5.0;
}

// PipeWire's SPA JSON takes plain double-quoted strings; device names are
// ASCII identifiers, but escape quotes and backslashes all the same.
static QByteArray quoted(const QString &text)
{
    QString escaped = text;
    escaped.replace("\\", "\\\\").replace("\"", "\\\"");
    return "\"" + escaped.toUtf8() + "\"";
}

// The engine's graph node, always named "nr" so links and live parameters
// read the same for both, and its own strength control.
static QByteArray engineNode(const QString &engine, const QString &plugin, int strength)
{
    if (engine == DeepFilter)
        return "          { type = ladspa name = nr plugin = " + quoted(plugin) + " label = deep_filter_mono\n"
               "            control = { \"Attenuation Limit (dB)\" = " + QByteArray::number(attenuationLimit(strength)) + " } }\n";
    return "          { type = ladspa name = nr plugin = " + quoted(plugin) + " label = noise_suppressor_mono\n"
           "            control = { \"VAD Threshold (%)\" = " + QByteArray::number(vadThreshold(strength))
           + " \"VAD Grace Period (ms)\" = 200 \"Retroactive VAD Grace (ms)\" = 50 } }\n";
}

static QByteArray strengthParam(const QString &engine, int strength)
{
    return engine == DeepFilter
        ? "\"nr:Attenuation Limit (dB)\" " + QByteArray::number(attenuationLimit(strength))
        : "\"nr:VAD Threshold (%)\" " + QByteArray::number(vadThreshold(strength));
}

QByteArray config(const QString &engine, const QString &microphone, int strength, bool highpass, int boostDb)
{
    const QByteArray gain = QByteArray::number(boostGain(boostDb), 'f', 4);
    const QByteArray hp = QByteArray::number(highpassFrequency(highpass), 'f', 1);
    // An absolute plugin path when it's installed, so LADSPA_PATH can't pick
    // up a different copy; the bare name otherwise, for PipeWire to search.
    QString plugin = findPlugin(engine);
    if (plugin.isEmpty())
        plugin = pluginFile(engine).chopped(3);
    const QByteArray input = engine == DeepFilter ? "nr:Audio In" : "nr:Input";
    const QByteArray output = engine == DeepFilter ? "nr:Audio Out" : "nr:Output";
    return QByteArray()
        + "# Written by Hush each time it starts. Changes here are overwritten.\n\n"
          "context.properties = { log.level = 2 }\n\n"
          "context.spa-libs = {\n"
          "  audio.convert.* = audioconvert/libspa-audioconvert\n"
          "  support.*       = support/libspa-support\n"
          "}\n\n"
          "context.modules = [\n"
          "  { name = libpipewire-module-rt args = { } flags = [ ifexists nofail ] }\n"
          "  { name = libpipewire-module-protocol-native }\n"
          "  { name = libpipewire-module-client-node }\n"
          "  { name = libpipewire-module-adapter }\n"
          "  { name = libpipewire-module-filter-chain\n"
          "    args = {\n"
          "      node.description = " + quoted(NodeDescription) + "\n"
          "      media.name       = " + quoted(NodeDescription) + "\n"
          "      filter.graph = {\n"
          "        nodes = [\n"
          "          # Boost first: quiet headset mics need it, and both engines\n"
          "          # judge speech better at a healthy level.\n"
          "          { type = builtin name = pre label = mixer control = { \"Gain 1\" = " + gain + " } }\n"
          "          { type = builtin name = hp label = bq_highpass control = { \"Freq\" = " + hp + " \"Q\" = 0.707 } }\n"
        + engineNode(engine, plugin, strength)
        + "        ]\n"
          "        links = [\n"
          "          { output = \"pre:Out\" input = \"hp:In\" }\n"
          "          { output = \"hp:Out\" input = " + quoted(input) + " }\n"
          "        ]\n"
          "        inputs  = [ \"pre:In 1\" ]\n"
          "        outputs = [ " + quoted(output) + " ]\n"
          "      }\n"
          "      # Both engines are built for 48 kHz audio.\n"
          "      audio.rate     = 48000\n"
          "      audio.channels = 1\n"
          "      audio.position = [ MONO ]\n"
          "      capture.props = {\n"
          "        node.name          = " + quoted(CaptureName) + "\n"
          "        # Passive: the microphone only opens while something listens to\n"
          "        # the Hush Microphone, so Hush costs nothing when unused.\n"
          "        node.passive       = true\n"
          "        target.object      = " + quoted(microphone) + "\n"
          "        # Wait for this device rather than cleaning some other mic.\n"
          "        node.dont-fallback = true\n"
          "        node.dont-move     = true\n"
          "        node.linger        = true\n"
          "      }\n"
          "      playback.props = {\n"
          "        node.name   = " + quoted(NodeName) + "\n"
          "        media.class = Audio/Source\n"
          "      }\n"
          "    }\n"
          "  }\n"
          "]\n";
}

QStringList liveParams(const QString &engine, int strength, bool highpass, int boostDb)
{
    const QString params = QString("{ params = [ %1 \"hp:Freq\" %2 \"pre:Gain 1\" %3 ] }")
                               .arg(QString::fromUtf8(strengthParam(engine, strength)))
                               .arg(highpassFrequency(highpass), 0, 'f', 1)
                               .arg(boostGain(boostDb), 0, 'f', 4);
    return {"set-param", CaptureName, "Props", params};
}

double level(const float *samples, qsizetype count)
{
    float peak = 0;
    for (qsizetype i = 0; i < count; ++i)
        peak = std::max(peak, std::fabs(samples[i]));
    if (peak <= 0.001f)
        return 0;
    const double db = 20.0 * std::log10(peak);
    return qBound(0.0, (db + 60.0) / 60.0, 1.0);
}

} // namespace Chain
