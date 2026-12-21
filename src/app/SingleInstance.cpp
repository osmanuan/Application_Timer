// Coordinates normal launches and tray launches through a per-user local socket.
#include "SingleInstance.h"
#include <QCryptographicHash>
#include <QDir>
#include <QLocalSocket>
#include <windows.h>

// Isolate the single-instance channel by user data path.
SingleInstance::SingleInstance(const QString &directory)
    : lock(QDir(directory).filePath("monitor.lock")) {
    lock.setStaleLockTime(0);
    channel = "LimitTimer-" + QString::fromLatin1(QCryptographicHash::hash(
        directory.toLower().toUtf8(), QCryptographicHash::Sha256).toHex().left(24));
}

// Only the owner of the lock can monitor apps and dispatch reminders.
SingleInstance::Result SingleInstance::start(bool silent) {
    if (!lock.tryLock(100)) {
        if (lock.error() != QLockFile::LockFailedError) return Failure;
        if (silent) return Existing;
        // Let the running process take focus on behalf of this manual launch.
        qint64 owner = 0;
        if (lock.getLockInfo(&owner, nullptr, nullptr) && owner > 0)
            AllowSetForegroundWindow(static_cast<DWORD>(owner));
        QLocalSocket signal;
        signal.connectToServer(channel);
        return signal.waitForConnected(1500) ? Existing : Failure;
    }
    server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&server, &QLocalServer::newConnection, this, [this] {
        while (auto *peer = server.nextPendingConnection()) {
            peer->disconnectFromServer();
            peer->deleteLater();
            emit showRequested();
        }
    });
    return server.listen(channel) ? Primary : Failure;
}
