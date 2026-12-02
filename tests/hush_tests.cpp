#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "chain.h"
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

    void configTargetsTheMicrophone()
    {
        const QString config = QString::fromUtf8(Chain::config("alsa_input.usb-mic", 50, true));
        QVERIFY(config.contains("target.object      = \"alsa_input.usb-mic\""));
        QVERIFY(config.contains("node.name   = \"hush_mic\""));
        QVERIFY(config.contains("\"VAD Threshold (%)\" = 48"));
        QVERIFY(config.contains("\"Freq\" = 80.0"));
        QVERIFY(config.contains("node.dont-fallback = true"));
        QVERIFY(config.contains("node.passive       = true"));
        QVERIFY(Chain::config("m", 50, false).contains("\"Freq\" = 5.0"));
    }

    void configEscapesQuotes()
    {
        QVERIFY(Chain::config("a\"b", 50, true).contains("\"a\\\"b\""));
    }

    void liveParamsTargetTheRunningChain()
    {
        const QStringList args = Chain::liveParams(100, false);
        QCOMPARE(args.size(), 4);
        QCOMPARE(args[0], QString("set-param"));
        QCOMPARE(args[1], QString("hush_mic.capture"));
        QCOMPARE(args[2], QString("Props"));
        QCOMPARE(args[3], QString("{ params = [ \"rnnoise:VAD Threshold (%)\" 95 \"hp:Freq\" 5.0 ] }"));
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

    void findsRnnoise()
    {
        QTemporaryDir dir;
        QVERIFY(Chain::findRnnoise({dir.path()}).isEmpty());
        write(dir.path() + "/librnnoise_ladspa.so", "");
        QCOMPARE(Chain::findRnnoise({"/nonexistent", dir.path()}), dir.path() + "/librnnoise_ladspa.so");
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
