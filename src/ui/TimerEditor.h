// Edits an independent draft with a segmented duration and three schedules.
#pragma once
#include "timer/UsageTracker.h"
#include <QCalendarWidget>
#include <QDialog>

class QLineEdit;
class QPushButton;
class QLabel;
class QButtonGroup;

class DatePicker : public QCalendarWidget {
    Q_OBJECT
public:
    // Initialize the calendar with dates from the saved schedule.
    explicit DatePicker(const QSet<QDate> &dates, QWidget *parent);
    // Return the independent set of checked dates.
    QSet<QDate> dates() const { return chosen; }
signals:
    // Notify the editor about selection changes across months.
    void changed();
protected:
    // Render all selected dates, including dates outside the current month.
    void paintCell(QPainter *painter, const QRect &rect, QDate date) const override;
private:
    QSet<QDate> chosen;
};

class TimerEditor : public QDialog {
    Q_OBJECT
public:
    // Build the duration controls and restore the saved draft.
    TimerEditor(const TimerRule &initial, QWidget *parent = nullptr);
    // Read input without altering the original rule.
    TimerRule resultRule() const;
protected:
    // Give the active field arrow key and wheel adjustment.
    bool eventFilter(QObject *watched, QEvent *event) override;
private:
    // Wrap a duration field within the hour or minute range.
    void step(int index, int amount);
    // Format one value as two digits.
    void setDigit(int index, int value);
    // Show only the controls relevant to the active schedule.
    void refresh();
    TimerRule original;
    QLineEdit *digits[3]{};
    QPushButton *days[7]{};
    QButtonGroup *modes;
    DatePicker *calendar;
    QWidget *week;
    QLabel *notice;
    QPushButton *save;
};
