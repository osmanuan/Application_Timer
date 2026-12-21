// Coordinates background work, UI events, reminder delivery and durable storage.
#include "AppController.h"
#include "ui/TimerEditor.h"
#include <QApplication>
#include <QFileDialog>
#include <QMessageBox>
#include <QSessionManager>
#include <QtConcurrentRun>
#include <windows.h>
#include <wtsapi32.h>

// All state mutation is confined to the main Qt event loop.
AppController::AppController(QString directory, const TimerState &initial, bool manageStartup)
    : store(std::move(directory)), window(&tracker), tray(manageStartup) {
    tracker.restore(initial);
    updateBlocks();
    locked = ProcessMonitor::desktopLocked();
    qApp->installNativeEventFilter(this);
    WTSRegisterSessionNotification(reinterpret_cast<HWND>(window.winId()), NOTIFY_FOR_THIS_SESSION);
    connect(&tray, &TrayController::openRequested, this, &AppController::showWindow);
    connect(&tray, &TrayController::exitRequested, qApp, &QApplication::quit);
    connect(&window, &MainWindow::opened, this, &AppController::discover);
    connect(&window, &MainWindow::editRequested, this, &AppController::edit);
    connect(&window, &MainWindow::imageRequested, this, &AppController::chooseImage);
    connect(&window, &MainWindow::removeRequested, this, [this](const QString &id) {
        tracker.remove(id);
        blockedSince.remove(id);
        checkpoint();
        window.updateTimers(true);
    });
    connect(&catalog, &QFutureWatcherBase::finished, this, [this] {
        window.setApps(catalog.result());
    });
    connect(&samples, &QFutureWatcherBase::finished, this, &AppController::applySample);
    connect(&reminders, &ReminderController::dismissed, this, &AppController::deliver, Qt::QueuedConnection);
    connect(&clock, &QTimer::timeout, this, &AppController::sample);
    connect(&autosave, &QTimer::timeout, this, &AppController::checkpoint);
    connect(qApp, &QGuiApplication::commitDataRequest, this, [this](QSessionManager &) { checkpoint(); });
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        clock.stop();
        autosave.stop();
        checkpoint();
    });
    clock.setTimerType(Qt::PreciseTimer);
    clock.start(250);
    autosave.start(15000);
    sample();
}

// Complete read-only worker tasks before destroying Qt infrastructure.
AppController::~AppController() {
    qApp->removeNativeEventFilter(this);
    WTSUnRegisterSessionNotification(reinterpret_cast<HWND>(window.winId()));
    catalog.waitForFinished();
    samples.waitForFinished();
}

// React to workstation lock and unlock while leaving elapsed time running.
bool AppController::nativeEventFilter(const QByteArray &, void *message, qintptr *) {
    const auto *msg = static_cast<MSG *>(message);
    if (msg->message == WM_WTSSESSION_CHANGE) {
        if (msg->wParam == WTS_SESSION_LOCK) locked = true;
        if (msg->wParam == WTS_SESSION_UNLOCK) {
            locked = false;
            QTimer::singleShot(250, this, &AppController::deliver);
        }
    }
    return false;
}

// A tray launch may carry SW_HIDE, which can override Qt's first native show.
void AppController::showWindow() {
    QWidget *target = QApplication::activeModalWidget();
    if (!target) target = &window;
    if (target->isMinimized()) target->showNormal();
    else target->show();
    if (QGuiApplication::platformName() == "windows") {
        const auto handle = reinterpret_cast<HWND>(target->winId());
        if (!IsWindowVisible(handle)) ShowWindow(handle, SW_SHOW);
    }
    target->raise();
    target->activateWindow();
}

// Opening the UI is the only operation that needs the full Shell catalog.
void AppController::discover() {
    if (!catalog.isRunning()) catalog.setFuture(QtConcurrent::run(&AppCatalog::discover));
}

// Supply rule names for launcher matching, with at most one job in flight.
void AppController::sample() {
    if (waiting) { resample = true; return; }
    const auto &rules = tracker.state().rules;
    QHash<QString, QString> targets;
    for (auto it = rules.cbegin(); it != rules.cend(); ++it)
        targets.insert(it.key(), it->name);
    waiting = true;
    samples.setFuture(QtConcurrent::run([targets] { return ProcessMonitor::sample(targets); }));
}

// Start blocking at expiry or monitor startup. Leave existing processes alone.
void AppController::updateBlocks() {
    const auto today = QDate::currentDate();
    const auto &rules = tracker.state().rules;
    for (auto it = rules.cbegin(); it != rules.cend(); ++it) {
        if (!it->exhausted(today)) blockedSince.remove(it.key());
        else if (!blockedSince.contains(it.key()))
            blockedSince.insert(it.key(), ProcessMonitor::timestamp());
    }
}

// A launch never waits for the user to dismiss an earlier warning.
void AppController::enforceLimits(const ProcessSample &snapshot) {
    const auto today = QDate::currentDate();
    const auto &rules = tracker.state().rules;
    for (auto it = blockedSince.cbegin(); it != blockedSince.cend(); ++it) {
        const auto rule = rules.constFind(it.key());
        if (rule == rules.cend() || !rule->exhausted(today)) continue;
        const auto result = ProcessMonitor::closeRelaunches(it.key(),it.value(),latest,snapshot);
        if (result == ProcessMonitor::CloseResult::None) continue;
        Reminder alert{it.key(),rule->name,rule->seconds,today};
        alert.kind = result == ProcessMonitor::CloseResult::Closed
            ? ReminderKind::Closed : ReminderKind::Failed;
        if (!locked && !ProcessMonitor::desktopLocked()) {
            tray.notify(alert);
            alert.traySent = true;
        }
        tracker.queueRelaunch(alert);
    }
}

// Charge a measured interval, persist expiries, and update only visible rows.
void AppController::applySample() {
    waiting = false;
    auto snapshot = samples.result();
    if (snapshot.valid) {
        enforceLimits(snapshot);
        latest = std::move(snapshot);
        tracker.observe(latest.running, latest.wall, latest.awakeMs, latest.ageMs);
        updateBlocks();
        if (window.isVisible()) window.updateTimers();
        if (!savingFailed) window.showNotice({});
        if (!tracker.state().pending.isEmpty()) {
            checkpoint();
            deliver();
        }
    } else {
        window.showNotice("Could not read the running apps. Retrying…");
    }
    if (resample) { resample = false; sample(); }
}

// Retain dirty state on failure so later checkpoints can retry.
void AppController::checkpoint() {
    if (!tracker.dirty()) return;
    QString error;
    if (store.save(tracker.state(),error)) {
        tracker.saved();
        if (savingFailed) window.showNotice({});
        savingFailed = false;
    } else {
        savingFailed = true;
        window.showNotice("Could not save timer changes. " + error);
    }
}

// Dequeue only on a visible desktop and only after the previous dialog closes.
void AppController::deliver() {
    if (locked || reminders.busy() || tracker.state().pending.isEmpty() || ProcessMonitor::desktopLocked())
        return;
    auto reminder = tracker.takeReminder();
    checkpoint();
    const auto path = tracker.state().image.isEmpty() ? QString() : store.imagePath();
    reminders.showReminder(reminder, path, latest.pids.value(reminder.id), tray);
}

// Commit an accepted draft while keeping usage accrued during editing.
void AppController::edit(const QString &id, const QString &name) {
    auto rule = tracker.state().rules.value(id);
    rule.name = name;
    TimerEditor dialog(rule,&window);
    if (dialog.exec() != QDialog::Accepted) return;
    tracker.configure(id,dialog.resultRule(),QDate::currentDate());
    updateBlocks();
    checkpoint();
    window.updateTimers(true);
    sample();
    deliver();
}

// Save a validated reminder image independently of the executable icon.
void AppController::chooseImage() {
    auto path = QFileDialog::getOpenFileName(&window,"Choose reminder picture",{},
                                             "Images (*.png *.jpg *.jpeg *.bmp)");
    if (path.isEmpty()) return;
    QString error;
    if (!store.saveImage(path,error)) {
        QMessageBox::warning(&window,"Cannot save picture",error);
        return;
    }
    tracker.setImage("popup.png");
    checkpoint();
}
