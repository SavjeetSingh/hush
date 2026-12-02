// Hush — removes background noise from your microphone, like NVIDIA
// Broadcast's noise removal, as a separate "Hush Microphone" in PipeWire.

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>
#include <cstdio>
#include <cstring>

#include "backend.h"
#include "chain.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    // `hush config <microphone> [strength] [deepfilter|rnnoise]` prints the
    // PipeWire config Hush would run, without starting anything.
    if (argc >= 3 && std::strcmp(argv[1], "config") == 0) {
        const int strength = argc >= 4 ? std::atoi(argv[3]) : 70;
        const QString engine = argc >= 5 ? QString::fromLocal8Bit(argv[4]) : Chain::DeepFilter;
        const QByteArray text = Chain::config(engine, QString::fromLocal8Bit(argv[2]), strength, true);
        std::fwrite(text.constData(), 1, text.size(), stdout);
        return 0;
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName("hush");
    app.setApplicationVersion("0.1.0");

    // Matches the window to hush.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("hush");
    app.setWindowIcon(QIcon::fromTheme("hush"));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;
    QObject::connect(&app, &QGuiApplication::aboutToQuit, &backend, &Backend::shutdown);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}
