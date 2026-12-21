// Initializes the local Windows application, restores state and owns the event loop.
#include "app/AppController.h"
#include "app/SingleInstance.h"
#include "windows/StartupManager.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QStandardPaths>

// Use a separate profile and no registry changes for an explicit test launch.
int main(int argc, char **argv) {
    QApplication app(argc,argv);
    app.setApplicationName("LimitTimer");
    app.setOrganizationName("LimitTimer");
    app.setApplicationDisplayName("Limit Timer");
    app.setQuitOnLastWindowClosed(false);
    app.setWindowIcon(QIcon(":/icons/limit-timer.ico"));
    app.setStyle("Fusion");
    QFile theme(":/theme.qss");
    if (theme.open(QIODevice::ReadOnly)) app.setStyleSheet(QString::fromUtf8(theme.readAll()));
    const bool test = app.arguments().contains("--test-profile");
    const bool silent = app.arguments().contains("--tray");
    if (test) QStandardPaths::setTestModeEnabled(true);
    QString directory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (test) directory += "/test-profile";
    QDir().mkpath(directory);
    SingleInstance single(directory);
    auto status = single.start(silent);
    if (status == SingleInstance::Existing) return 0;
    if (status == SingleInstance::Failure) {
        QMessageBox::warning(nullptr, "Limit Timer", "Could not open the current timer session. Check your data folder permissions.");
        return 1;
    }
    TimerState initial;
    QString error;
    if (!StateStore(directory).load(initial,error)) {
        QMessageBox::critical(nullptr, "Limit Timer", error);
        return 1;
    }
    if (!test && !StartupManager::initialize())
        QMessageBox::warning(nullptr,"Limit Timer","Windows startup could not be enabled. Try again from the tray menu.");
    AppController controller(directory,initial,!test);
    QObject::connect(&single,&SingleInstance::showRequested,&controller,&AppController::showWindow);
    if (!silent || !QSystemTrayIcon::isSystemTrayAvailable()) controller.showWindow();
    return app.exec();
}
