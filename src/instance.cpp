#include "instance.h"

#include <QLocalSocket>
#include <unistd.h>

Instance::Instance(const QString &name, QObject *parent)
    : QObject(parent), m_name(name.isEmpty() ? QString("hush-%1").arg(::getuid()) : name)
{
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *socket = m_server.nextPendingConnection()) {
            connect(socket, &QLocalSocket::readyRead, this, [this, socket] {
                while (socket->canReadLine())
                    emit command(QString::fromUtf8(socket->readLine()).trimmed());
            });
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        }
    });
}

bool Instance::claim()
{
    if (send(QString()))
        return false;
    // Nobody answered, so a socket file left here is from a copy that
    // crashed; clear it rather than refusing to start.
    QLocalServer::removeServer(m_name);
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    return m_server.listen(m_name);
}

bool Instance::send(const QString &command) const
{
    QLocalSocket socket;
    socket.connectToServer(m_name);
    if (!socket.waitForConnected(500))
        return false;
    if (!command.isEmpty()) {
        socket.write(command.toUtf8() + "\n");
        socket.waitForBytesWritten(500);
    }
    socket.disconnectFromServer();
    return true;
}
