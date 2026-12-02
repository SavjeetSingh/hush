#include "chain.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtGlobal>
#include <cmath>

namespace Chain {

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

QByteArray config(const QString &microphone, int strength, bool highpass)
{
    const QByteArray vad = QByteArray::number(vadThreshold(strength));
    const QByteArray hp = QByteArray::number(highpassFrequency(highpass), 'f', 1);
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
          "          { type = builtin name = hp label = bq_highpass control = { \"Freq\" = " + hp + " \"Q\" = 0.707 } }\n"
          "          { type = ladspa name = rnnoise plugin = \"librnnoise_ladspa\" label = noise_suppressor_mono\n"
          "            control = { \"VAD Threshold (%)\" = " + vad + " \"VAD Grace Period (ms)\" = 200 \"Retroactive VAD Grace (ms)\" = 50 } }\n"
          "        ]\n"
          "        links = [ { output = \"hp:Out\" input = \"rnnoise:Input\" } ]\n"
          "        inputs  = [ \"hp:In\" ]\n"
          "        outputs = [ \"rnnoise:Output\" ]\n"
          "      }\n"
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

QStringList liveParams(int strength, bool highpass)
{
    const QString params = QString("{ params = [ \"rnnoise:VAD Threshold (%)\" %1 \"hp:Freq\" %2 ] }")
                               .arg(vadThreshold(strength))
                               .arg(highpassFrequency(highpass), 0, 'f', 1);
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

QString findRnnoise(const QStringList &searchPath)
{
    QStringList directories = searchPath;
    if (directories.isEmpty()) {
        directories = qEnvironmentVariable("LADSPA_PATH").split(':', Qt::SkipEmptyParts);
        directories << "/usr/lib/ladspa" << "/usr/lib64/ladspa" << "/usr/local/lib/ladspa";
    }
    for (const auto &directory : directories) {
        const QString path = directory + "/librnnoise_ladspa.so";
        if (QFileInfo::exists(path))
            return path;
    }
    return {};
}

} // namespace Chain
