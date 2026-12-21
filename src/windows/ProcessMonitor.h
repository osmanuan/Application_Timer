// Samples active apps and closes verified relaunches in this Windows session.
#pragma once
#include <QPoint>
#include <QSet>
#include <QString>
#include <QHash>
#include <QDateTime>

struct ProcessInstance {
    quint64 created = 0;
    QString identity;
    quint32 parent = 0;
};

struct ProcessSample {
    QSet<QString> running;
    QHash<QString, QSet<quint32>> pids;
    QHash<quint32, ProcessInstance> instances;
    QHash<QString, qint64> ageMs;
    QDateTime wall;
    qint64 awakeMs = 0;
    bool valid = true;
};

class ProcessMonitor {
public:
    enum class CloseResult { None, Closed, Failed };
    // Record when a rule starts blocking new launches, in Windows file time.
    static quint64 timestamp();
    // Close only fresh instances belonging to this expired rule.
    static CloseResult closeRelaunches(const QString &id, quint64 since,
                                      const ProcessSample &previous, const ProcessSample &current);
    // Match configured IDs and names against running Windows processes.
    static ProcessSample sample(const QHash<QString, QString> &tracked);
    // Read milliseconds that exclude system sleep and hibernation.
    static qint64 awakeTime();
    // Detect a locked or otherwise unavailable interactive desktop.
    static bool desktopLocked();
    // Locate the native monitor of the largest visible window for a matched process.
    static QString monitorName(const QSet<quint32> &pids);
};
