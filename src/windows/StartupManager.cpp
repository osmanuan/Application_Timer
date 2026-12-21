// Keeps startup registration per user and avoids re-enabling a disabled entry.
#include "StartupManager.h"
#include <QCoreApplication>
#include <QDir>
#include <QSettings>

// Restrict startup changes to the current Windows account.
static QString runKey() {
    return QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run");
}

// Read only the named value for this application.
bool StartupManager::enabled() {
    QSettings startup(runKey(), QSettings::NativeFormat);
    return startup.contains("LimitTimer");
}

// Register a silent startup or remove the Limit Timer value on request.
bool StartupManager::setEnabled(bool on) {
    QSettings startup(runKey(), QSettings::NativeFormat);
    if (on) {
        const auto path = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
        const auto command = QStringLiteral("\"%1\" --tray").arg(path);
        if (startup.value("LimitTimer").toString() != command)
            startup.setValue("LimitTimer", command);
    } else {
        startup.remove("LimitTimer");
    }
    startup.sync();
    if (startup.status() != QSettings::NoError) return false;
    QSettings settings;
    if (!settings.value("startupConfigured").toBool())
        settings.setValue("startupConfigured", true);
    return true;
}

// Refresh an existing path when the release directory is moved.
bool StartupManager::initialize() {
    if (!QSettings().value("startupConfigured", false).toBool() || enabled())
        return setEnabled(true);
    return true;
}
