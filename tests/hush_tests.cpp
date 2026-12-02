#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "autostart.h"
#include "chain.h"
#include "instance.h"
#include "theme.h"
#include "translator.h"

class HushTests : public QObject {
    Q_OBJECT

private slots:
    void keepsOnlyHardwareMicrophones()
    {
        const QByteArray json = R"([
          {"name":"alsa_output.x.monitor","description":"Monitor of X","properties":{"media.class":"Audio/Sink","device.class":"monitor"}},
          {"name":"alsa_input.usb-mic","description":"USB Mic","properties":{"media.class":"Audio/Source","device.class":"sound"}},
          {"name":"omarchy_mic_fx","description":"Mic FX","properties":{"media.class":"Audio/Source"}},
          {"name":"hush_mic","description":"Hush Microphone","properties":{"media.class":"Audio/Source"}},
          {"name":"alsa_input.pci","description":"","properties":{"media.class":"Audio/Source","device.class":"sound"}}
        ])";
        const QVariantList mics = Chain::parseMicrophones(json);
        QCOMPARE(mics.size(), 2);
        QCOMPARE(mics[0].toMap().value("name").toString(), QString("alsa_input.usb-mic"));
        QCOMPARE(mics[0].toMap().value("description").toString(), QString("USB Mic"));
        QCOMPARE(mics[1].toMap().value("description").toString(), QString("alsa_input.pci"));
        QVERIFY(Chain::parseMicrophones("not json").isEmpty());
    }

    void strengthMapsToVadThreshold()
    {
        QCOMPARE(Chain::vadThreshold(0), 0);
        QCOMPARE(Chain::vadThreshold(100), 95);
        QCOMPARE(Chain::vadThreshold(150), 95);
        QCOMPARE(Chain::vadThreshold(-5), 0);
    }

    void strengthMapsToAttenuationLimit()
    {
        QCOMPARE(Chain::attenuationLimit(0), 6);
        QCOMPARE(Chain::attenuationLimit(50), 53);
        QCOMPARE(Chain::attenuationLimit(100), 100);
        QCOMPARE(Chain::attenuationLimit(400), 100);
    }

    void rnnoiseConfigTargetsTheMicrophone()
    {
        const QString config = QString::fromUtf8(Chain::config(Chain::RNNoise, "alsa_input.usb-mic", 50, true));
        QVERIFY(config.contains("target.object      = \"alsa_input.usb-mic\""));
        QVERIFY(config.contains("node.name   = \"hush_mic\""));
        QVERIFY(config.contains("label = noise_suppressor_mono"));
        QVERIFY(config.contains("\"VAD Threshold (%)\" = 48"));
        QVERIFY(config.contains("input = \"nr:Input\""));
        QVERIFY(config.contains("outputs = [ \"nr:Output\" ]"));
        QVERIFY(config.contains("\"Freq\" = 80.0"));
        QVERIFY(config.contains("node.dont-fallback = true"));
        QVERIFY(config.contains("node.passive       = true"));
        QVERIFY(Chain::config(Chain::RNNoise, "m", 50, false).contains("\"Freq\" = 5.0"));
    }

    void deepFilterConfigUsesItsPorts()
    {
        const QString config = QString::fromUtf8(Chain::config(Chain::DeepFilter, "alsa_input.usb-mic", 50, true));
        QVERIFY(config.contains("label = deep_filter_mono"));
        QVERIFY(config.contains("\"Attenuation Limit (dB)\" = 53"));
        QVERIFY(config.contains("input = \"nr:Audio In\""));
        QVERIFY(config.contains("outputs = [ \"nr:Audio Out\" ]"));
        QVERIFY(!config.contains("VAD"));
    }

    void configEscapesQuotes()
    {
        QVERIFY(Chain::config(Chain::RNNoise, "a\"b", 50, true).contains("\"a\\\"b\""));
    }

    void liveParamsTargetTheRunningChain()
    {
        const QStringList args = Chain::liveParams(Chain::RNNoise, 100, false);
        QCOMPARE(args.size(), 4);
        QCOMPARE(args[0], QString("set-param"));
        QCOMPARE(args[1], QString("hush_mic.capture"));
        QCOMPARE(args[2], QString("Props"));
        QCOMPARE(args[3], QString("{ params = [ \"nr:VAD Threshold (%)\" 95 \"hp:Freq\" 5.0 \"pre:Gain 1\" 1.0000 ] }"));
        QCOMPARE(Chain::liveParams(Chain::DeepFilter, 0, true, 20)[3],
                 QString("{ params = [ \"nr:Attenuation Limit (dB)\" 6 \"hp:Freq\" 80.0 \"pre:Gain 1\" 10.0000 ] }"));
    }

    void boostIsDecibels()
    {
        QCOMPARE(Chain::boostGain(0), 1.0);
        QVERIFY(qAbs(Chain::boostGain(6) - 1.9953) < 0.001);
        QCOMPARE(Chain::boostGain(20), 10.0);
        QCOMPARE(Chain::boostGain(99), Chain::boostGain(24));
        const QString config = QString::fromUtf8(Chain::config(Chain::DeepFilter, "m", 50, true, 20));
        QVERIFY(config.contains("label = mixer control = { \"Gain 1\" = 10.0000 }"));
        QVERIFY(config.contains("inputs  = [ \"pre:In 1\" ]"));
        QVERIFY(config.contains("{ output = \"pre:Out\" input = \"hp:In\" }"));
    }

    void levelsReadInDecibels()
    {
        const float silence[4] = {0, 0, 0, 0};
        const float full[3] = {0.1f, -1.0f, 0.5f};
        const float quiet[1] = {0.031623f}; // -30 dBFS
        QCOMPARE(Chain::level(silence, 4), 0.0);
        QCOMPARE(Chain::level(full, 3), 1.0);
        QVERIFY(qAbs(Chain::level(quiet, 1) - 0.5) < 0.01);
    }

    void findsEnginePlugins()
    {
        QTemporaryDir dir;
        QVERIFY(Chain::findPlugin(Chain::RNNoise, {dir.path()}).isEmpty());
        QVERIFY(Chain::findPlugin(Chain::DeepFilter, {dir.path()}).isEmpty());
        write(dir.path() + "/librnnoise_ladspa.so", "");
        write(dir.path() + "/libdeep_filter_ladspa.so", "");
        QCOMPARE(Chain::findPlugin(Chain::RNNoise, {"/nonexistent", dir.path()}), dir.path() + "/librnnoise_ladspa.so");
        QCOMPARE(Chain::findPlugin(Chain::DeepFilter, {dir.path()}), dir.path() + "/libdeep_filter_ladspa.so");
        QCOMPARE(Chain::packageName(Chain::DeepFilter), QString("deepfilternet-ladspa"));
    }

    void autostartWritesAndRemovesTheEntry()
    {
        QTemporaryDir dir;
        const QString autostart = dir.path() + "/autostart";
        QVERIFY(!Autostart::enabled(autostart));
        QVERIFY(Autostart::setEnabled(true, autostart));
        QVERIFY(Autostart::enabled(autostart));
        QFile entry(Autostart::path(autostart));
        QVERIFY(entry.open(QIODevice::ReadOnly));
        const QByteArray text = entry.readAll();
        QVERIFY(text.contains("Exec=hush --background\n"));
        QVERIFY(text.startsWith("[Desktop Entry]\n"));
        QVERIFY(Autostart::setEnabled(false, autostart));
        QVERIFY(!Autostart::enabled(autostart));
        QVERIFY(Autostart::setEnabled(false, autostart));
    }

    void onlyOneInstanceRuns()
    {
        const QString name = QString("hush-test-%1").arg(QCoreApplication::applicationPid());
        Instance first(name), second(name);
        QVERIFY(!first.send("show"));
        QVERIFY(first.claim());
        QVERIFY(!second.claim());

        QSignalSpy received(&first, &Instance::command);
        QVERIFY(second.send("toggle"));
        QTRY_COMPARE(received.count(), 1);
        QCOMPARE(received.first().first().toString(), QString("toggle"));
    }

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccent()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        write(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\n");
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    void translatorFallsBackToEnglish()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Strength").isNull());
    }

private:
    static void write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(HushTests)
#include "hush_tests.moc"
