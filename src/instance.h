#pragma once

#include <QLocalServer>
#include <QObject>

// Keeps Hush to one copy per user. The first copy listens on a local socket;
// later launches (the app launcher, `hush toggle`, a keybinding) hand it a
// command and exit, so there is only ever one Hush Microphone.
class Instance : public QObject {
    Q_OBJECT

public:
    explicit Instance(const QString &name = {}, QObject *parent = nullptr);

    // Becomes the running copy. False when another copy already is.
    bool claim();

    // Hands `command` to the running copy. False when none is running.
    bool send(const QString &command) const;

signals:
    void command(const QString &command);

private:
    QString m_name;
    QLocalServer m_server;
};
