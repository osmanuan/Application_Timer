// Owns the single application lifecycle and connects Qt widgets to timing.
#pragma once
#include "ui/MainWindow.h"
#include "windows/ProcessMonitor.h"
#include "storage/StateStore.h"
#include "notifications/Reminders.h"
#include <QAbstractNativeEventFilter>
#include <QFutureWatcher>
#include <QTimer>

class AppController : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT
public:
    // Start the tray, scheduler, catalog and background process sampling.
    AppController(QString directory, const TimerState &initial, bool manageStartup);
    // Release Windows session notifications and wait for worker completion.
    ~AppController() override;
    // Restore the application or bring an active dialog forward.
    void showWindow();
    // Keep reminders pending while the Windows session is locked.
    bool nativeEventFilter(const QByteArray &type, void *message, qintptr *result) override;
private:
    // Start one non-overlapping process snapshot.
    void sample();
    // Process worker results on the UI thread.
    void applySample();
    // Record expiry boundaries for the current local day and configured limits.
    void updateBlocks();
    // Close new launches independently of popup visibility and dismissal.
    void enforceLimits(const ProcessSample &snapshot);
    // Flush the current checkpoint if there were changes.
    void checkpoint();
    // Show the oldest pending reminder when the desktop is available.
    void deliver();
    // Open a draft editor and apply only accepted changes.
    void edit(const QString &id, const QString &name);
    // Validate and save a local copy of the selected picture.
    void chooseImage();
    // Refresh shell metadata in a worker.
    void discover();
    StateStore store;
    UsageTracker tracker;
    MainWindow window;
    TrayController tray;
    ReminderController reminders;
    QFutureWatcher<QList<AppInfo>> catalog;
    QFutureWatcher<ProcessSample> samples;
    QTimer clock;
    QTimer autosave;
    ProcessSample latest;
    QHash<QString, quint64> blockedSince;
    bool locked = false;
    bool savingFailed = false;
    bool waiting = false;
    bool resample = false;
};
