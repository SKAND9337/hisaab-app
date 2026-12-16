#pragma once

#include <QLocalServer>
#include <QLockFile>
#include <QObject>

namespace calc {

// Keeps one Hisaab per user session. The lock decides who is first; the socket
// lets later launches ask the first one to come to the front.
class SingleInstance : public QObject {
    Q_OBJECT

public:
    explicit SingleInstance(QObject *parent = nullptr);

    // True if this is the only instance. Otherwise the running one is notified.
    // Does not need a QGuiApplication, so a repeat launch exits almost instantly.
    bool acquire();

    // Starts accepting requests from later launches. Needs the application object,
    // since socket notifiers only work once its event dispatcher exists.
    void listen();

Q_SIGNALS:
    void activationRequested();

private:
    void notifyRunningInstance() const;
    void handleConnection();

    QString m_socketPath;
    QLockFile m_lock;
    QLocalServer m_server;
};

} // namespace calc
