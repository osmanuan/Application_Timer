// Keeps the visible pop-up independent of Windows' desktop notification settings.
#include "Reminders.h"
#include "windows/ProcessMonitor.h"
#include "windows/StartupManager.h"
#include <QApplication>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScreen>
#include <QVBoxLayout>

// Provide restore, startup and exit actions even when no window is visible.
TrayController::TrayController(bool manageStartup)
    : tray(QApplication::windowIcon()) {
    tray.setToolTip("Limit Timer");
    menu.addAction("Open Limit Timer", this, &TrayController::openRequested);
    if (manageStartup) {
        auto *startup = menu.addAction("Start with Windows");
        startup->setCheckable(true);
        startup->setChecked(StartupManager::enabled());
        connect(startup, &QAction::triggered, this, [startup](bool on) {
            if (!StartupManager::setEnabled(on)) {
                startup->setChecked(StartupManager::enabled());
                QMessageBox::warning(nullptr, "Limit Timer", "Could not change startup settings.");
            }
        });
    }
    menu.addSeparator();
    menu.addAction("Exit", this, &TrayController::exitRequested);
    tray.setContextMenu(&menu);
    connect(&tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason why) {
        if (why == QSystemTrayIcon::Trigger || why == QSystemTrayIcon::DoubleClick)
            emit openRequested();
    });
    tray.show();
}

// Explain the outcome in both the desktop notification and the popup.
static QString reminderTitle(ReminderKind kind) {
    if (kind == ReminderKind::Closed) return "Time limit reached · App closed";
    if (kind == ReminderKind::Failed) return "Could not close app";
    return "Time limit reached";
}

// Request a notification for the initial warning or a later launch attempt.
void TrayController::notify(const Reminder &r) {
    tray.showMessage(reminderTitle(r.kind), r.name + "  ·  " + durationText(r.seconds),
                     QSystemTrayIcon::Information, 8000);
}

// Build a non-blocking dialog that also works without an image.
LimitPopup::LimitPopup(const Reminder &r, const QString &imagePath, QScreen *screen) {
    setWindowTitle("Limit Timer");
    setObjectName("popup");
    setWindowFlags(Qt::Dialog | Qt::WindowStaysOnTopHint | Qt::WindowCloseButtonHint);
    setAttribute(Qt::WA_DeleteOnClose);
    const QRect area = screen->availableGeometry();
    setFixedWidth(qMin(416, area.width()-24));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(26,24,26,24);
    layout->setSpacing(15);
    auto *title = new QLabel(reminderTitle(r.kind));
    title->setObjectName("title");
    title->setWordWrap(true);
    title->setAlignment(Qt::AlignCenter);
    layout->addWidget(title);
    QPixmap pixmap;
    if (!imagePath.isEmpty() && pixmap.load(imagePath)) {
        auto *image = new QLabel;
        image->setAlignment(Qt::AlignCenter);
        image->setPixmap(pixmap.scaled(width()-52, qMax(60,qMin(255, area.height()-300)),
                                       Qt::KeepAspectRatio, Qt::SmoothTransformation));
        layout->addWidget(image);
    }
    QString text = r.name + "\n" + durationText(r.seconds)
        + (r.day == QDate::currentDate() ? QString() : "  ·  " + r.day.toString(Qt::ISODate));
    if (r.kind == ReminderKind::Failed)
        text += "\nThe limit was reached. Windows couldn't close the app. Please close it manually.";
    else if (r.kind == ReminderKind::Limit && r.day == QDate::currentDate())
        text += "\nSave your work. Reopening this app while the limit is reached will close it immediately.";
    auto *description = new QLabel(text);
    description->setTextFormat(Qt::PlainText);
    description->setAlignment(Qt::AlignCenter);
    description->setWordWrap(true);
    layout->addWidget(description);
    auto *ok = new QPushButton("OK");
    ok->setObjectName("primary");
    ok->setDefault(true);
    ok->setMinimumHeight(42);
    connect(ok,&QPushButton::clicked,this,&QDialog::accept);
    layout->addWidget(ok);
    setScreen(screen);
    adjustSize();
    move(area.center() - rect().center());
}

// Center on the timed program's screen, falling back to the primary screen.
void ReminderController::showReminder(const Reminder &r, const QString &path,
                                      const QSet<quint32> &pids, TrayController &tray) {
    auto *screen = QGuiApplication::primaryScreen();
    const auto name = ProcessMonitor::monitorName(pids);
    for (auto *candidate : QGuiApplication::screens())
        if (!name.isEmpty() && candidate->name() == name) screen = candidate;
    active = new LimitPopup(r, path, screen);
    if (QApplication::activeModalWidget()) active->setWindowModality(Qt::ApplicationModal);
    connect(active, &QDialog::finished, this, [this] {
        active.clear();
        emit dismissed();
    });
    if (!r.traySent) tray.notify(r);
    active->show();
    active->move(screen->availableGeometry().center() - QRect(QPoint(),active->frameGeometry().size()).center());
    active->raise();
    active->activateWindow();
}
