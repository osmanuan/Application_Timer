// Displays Windows applications and actions for editing their saved limits.
#pragma once
#include "timer/UsageTracker.h"
#include "windows/AppCatalog.h"
#include <QAbstractListModel>
#include <QStyledItemDelegate>
#include <QMainWindow>
class QListView;
class QLineEdit;
class QLabel;

class AppListModel : public QAbstractListModel {
public:
    // Construct a model shared between the two tabs.
    explicit AppListModel(QObject *parent) : QAbstractListModel(parent) {}
    // Return the size of the current filter result.
    int rowCount(const QModelIndex &parent = {}) const override;
    // Supply the app name and available timer details for accessibility.
    QVariant data(const QModelIndex &index, int role) const override;
    // Update the underlying catalog after discovery.
    void setApps(QList<AppInfo> items);
    // Combine the current tab and app name search.
    void filter(bool adjusted, const QString &query = {});
    // Return the metadata for one row.
    const AppInfo &item(int row) const { return visible.at(row); }
    // Set the timing source; only the controller can modify it.
    void setTracker(const UsageTracker *tracker) { source = tracker; }
    // Find the saved rule for a displayed application.
    const TimerRule *rule(const QString &id) const;
private:
    QList<AppInfo> all;
    QList<AppInfo> visible;
    const UsageTracker *source = nullptr;
};

class AppCardDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    // Reserve the last 20 logical pixels for the gap below a card.
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {0, 106}; }
    // Draw a single app card, its status, timer and pencil.
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    // Create the two tabs, picture button and scrollable list.
    explicit MainWindow(const UsageTracker *tracker);
    // Populate both tabs from one detected app catalog.
    void setApps(QList<AppInfo> apps);
    // Refilter rules or repaint current countdowns without losing scroll position.
    void updateTimers(bool refilter = false);
    // Display a storage or monitoring problem above the list.
    void showNotice(const QString &message);
signals:
    // Edit the clicked app in the timer dialog.
    void editRequested(const QString &id, const QString &name);
    // Request removal from the adjusted list.
    void removeRequested(const QString &id);
    // Open the reminder picture chooser.
    void imageRequested();
    // Notify the controller that the list may need refreshing.
    void opened();
protected:
    // Closing the window keeps the tray monitor alive.
    void closeEvent(QCloseEvent *event) override;
    // Refresh app registrations when restoring the window.
    void showEvent(QShowEvent *event) override;
private:
    // Open a supported, unambiguous row.
    void edit(const QModelIndex &index);
    // Provide the optional removal action outside the timer editor.
    void contextMenu(const QPoint &position);
    AppListModel *model;
    QLineEdit *search;
    QListView *list;
    QLabel *empty;
    QLabel *notice;
    bool adjusted = false;
    bool loaded = false;
};
