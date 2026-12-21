// Implements the tray menu, system alerts and a separate image reminder window.
#pragma once
#include "timer/UsageTracker.h"
#include <QDialog>
#include <QMenu>
#include <QPointer>
#include <QSystemTrayIcon>

class TrayController : public QObject {
    Q_OBJECT
public:
    // Attach a menu and restore action to the tray icon.
    explicit TrayController(bool manageStartup);
    // Send an independent Windows desktop notification.
    void notify(const Reminder &reminder);
signals:
    // Bring the main window to the foreground.
    void openRequested();
    // Save and exit the background process.
    void exitRequested();
private:
    QMenu menu;
    QSystemTrayIcon tray;
};

class LimitPopup : public QDialog {
public:
    // Present the chosen image, timed application and duration.
    LimitPopup(const Reminder &reminder, const QString &imagePath, QScreen *screen);
};

class ReminderController : public QObject {
    Q_OBJECT
public:
    // Return whether the previous reminder is still visible.
    bool busy() const { return !active.isNull(); }
    // Show a notification and a centered reminder without terminating apps.
    void showReminder(const Reminder &r, const QString &path, const QSet<quint32> &pids, TrayController &tray);
signals:
    // Resume delivery of the saved queue after the popup closes.
    void dismissed();
private:
    QPointer<LimitPopup> active;
};
