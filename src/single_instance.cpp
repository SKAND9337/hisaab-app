#include "single_instance.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDir>
#include <QLocalSocket>
#include <QStandardPaths>
#include <QThread>

namespace calc {

namespace {
constexpr const char *TokenVariable = "XDG_ACTIVATION_TOKEN";

QString runtimePath(const QString &name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty()) {
        dir = QDir::tempPath();
    }
    return dir + QLatin1Char('/') + name;
}
} // namespace

SingleInstance::SingleInstance(QObject *parent)
    : QObject(parent),
      m_socketPath(runtimePath(QStringLiteral("hisaab.sock"))),
      m_lock(runtimePath(QStringLiteral("hisaab.lock"))) {
    // Never expire by age; a lock left by a crashed process is still detected
    m_lock.setStaleLockTime(0);
    connect(&m_server, &QLocalServer::newConnection, this, &SingleInstance::handleConnection);
}

bool SingleInstance::acquire() {
    if (!m_lock.tryLock(0)) {
        if (m_lock.error() == QLockFile::LockFailedError) {
            notifyRunningInstance();
            return false;
        }
        // Lock file not usable (e.g. read-only directory): better to open than to refuse
    }
    return true;
}

void SingleInstance::listen() {
    if (!m_lock.isLocked()) {
        return;
    }
    // We hold the lock, so any existing socket is a leftover
    QLocalServer::removeServer(m_socketPath);
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    m_server.listen(m_socketPath);
    connect(qApp, &QCoreApplication::aboutToQuit, &m_server, &QLocalServer::close);
}

void SingleInstance::notifyRunningInstance() const {
    // The first instance may hold the lock but not be listening yet
    QDeadlineTimer deadline(500);
    do {
        QLocalSocket socket;
        socket.connectToServer(m_socketPath);
        if (socket.waitForConnected(100)) {
            // Wayland only lets a window take focus with the launcher's token
            socket.write(qgetenv(TokenVariable) + '\n');
            socket.waitForBytesWritten(200);
            socket.disconnectFromServer();
            return;
        }
        QThread::msleep(20);
    } while (!deadline.hasExpired());
}

void SingleInstance::handleConnection() {
    while (QLocalSocket *socket = m_server.nextPendingConnection()) {
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        const auto read = [this, socket]() {
            if (!socket->canReadLine()) {
                return;
            }
            const QByteArray token = socket->readLine().trimmed();
            if (!token.isEmpty()) {
                qputenv(TokenVariable, token); // consumed by Qt's Wayland plugin
            }
            Q_EMIT activationRequested();
        };
        connect(socket, &QLocalSocket::readyRead, this, read);
        read();
    }
}

} // namespace calc
