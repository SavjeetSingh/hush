// Hush — removes background noise from your microphone, like NVIDIA
// Broadcast's noise removal, as a separate "Hush Microphone" in PipeWire.
//
//   hush               open the window (or bring the running one forward)
//   hush --background  run without a window, noise removal on (used at login)
//   hush toggle        turn noise removal on or off, e.g. from a keybinding
//   hush quit          stop the running copy
//   hush config <microphone> [strength] [deepfilter|rnnoise]
//                      print the PipeWire config Hush would run

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QUrl>
#include <cstdio>
#include <cstring>

#include "backend.h"
#include "chain.h"
#include "instance.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    const QString command = argc >= 2 ? QString::fromLocal8Bit(argv[1]) : QString();

    if (command == "config" && argc >= 3) {
        const int strength = argc >= 4 ? std::atoi(argv[3]) : 70;
        const QString engine = argc >= 5 ? QString::fromLocal8Bit(argv[4]) : Chain::DeepFilter;
        const QByteArray text = Chain::config(engine, QString::fromLocal8Bit(argv[2]), strength, true);
        std::fwrite(text.constData(), 1, text.size(), stdout);
        return 0;
    }
    if (!command.isEmpty() && !QStringList{"--background", "toggle", "quit", "show"}.contains(command)) {
        std::fprintf(stderr, "Usage: hush [--background | toggle | quit | config <microphone>]\n");
        return 1;
    }

    // Commands for a copy that's already running need no display.
    Instance instance;
    if (instance.send(command.isEmpty() ? "show" : command == "--background" ? "" : command))
        return 0;
    if (command == "quit")
        return 0;

    // From here on this is the running copy. `toggle` with nothing running
    // starts Hush in the background with noise removal on.
    const bool background = command == "--background" || command == "toggle";

    QGuiApplication app(argc, argv);
    app.setApplicationName("hush");
    app.setApplicationVersion("0.2.0");
    app.setDesktopFileName("hush");
    app.setWindowIcon(QIcon::fromTheme("hush"));
    // The window decides when Hush quits; hiding it must not.
    app.setQuitOnLastWindowClosed(false);

    if (!instance.claim()) {
        std::fprintf(stderr, "hush: couldn't claim the single-instance socket\n");
        return 1;
    }

    QQuickStyle::setStyle("Material");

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
    engine.rootContext()->setContextProperty("startHidden", background);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());

    auto show = [window] {
        window->show();
        window->raise();
        window->requestActivate();
    };
    QObject::connect(&instance, &Instance::command, &app, [&](const QString &received) {
        if (received == "show")
            show();
        else if (received == "toggle")
            backend.toggle();
        else if (received == "quit")
            backend.quit();
    });

    if (background)
        backend.setActive(true);

    return app.exec();
}
