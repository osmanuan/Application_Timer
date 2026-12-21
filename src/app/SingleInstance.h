// Ensures that one user has only one active timer process.
#pragma once
#include <QLockFile>
#include <QLocalServer>

class SingleInstance : public QObject {
    Q_OBJECT
public:
    enum Result { Primary, Existing, Failure };
    // Use an OS-local data folder shared by every copy of this application.
    explicit SingleInstance(const QString &directory);
    // Acquire the lock or tell the existing process to show the window.
    Result start(bool silent);
signals:
    // Ask the tray instance to restore its main window.
    void showRequested();
private:
    QLockFile lock;
    QLocalServer server;
    QString channel;
};
