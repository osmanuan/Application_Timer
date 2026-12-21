// Represents Windows application entries independently of the Qt views.
#pragma once
#include <QImage>
#include <QString>
#include <QList>

struct AppInfo {
    QString id;
    QString name;
    QImage icon;
};

class AppCatalog {
public:
    // Enumerate launchable apps from the current Windows account.
    static QList<AppInfo> discover();
    // Normalize desktop paths identically for shortcuts and live processes.
    static QString pathId(QString path);
};
