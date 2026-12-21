// Defines a calendar rule and the per-app state owned by the timer engine.
// All durations use milliseconds internally, except the user-selected limit.
#pragma once
#include <QDateTime>
#include <QHash>
#include <QMap>
#include <QSet>

enum class Mode { Daily, Weekly, Custom };

struct Schedule {
    Mode mode = Mode::Daily;
    QSet<int> weekdays;
    QSet<QDate> dates;

    // Check the local calendar date against the chosen schedule.
    bool applies(QDate day) const;
    // Reject empty or invalid weekly and custom selections.
    bool valid() const;
};

struct TimerRule {
    QString name;
    int seconds = 1800;
    Schedule schedule;
    QDate usageDay;
    qint64 usedMs = 0;
    QDate lastReminder;

    // Round a positive fraction up so zero coincides with expiry.
    int remaining(QDate day) const;
    // Allow launches on unscheduled days or while any budget remains.
    bool exhausted(QDate day) const { return schedule.applies(day) && remaining(day) == 0; }
};

enum class ReminderKind { Limit, Closed, Failed };

struct Reminder {
    QString id;
    QString name;
    int seconds;
    QDate day;
    ReminderKind kind = ReminderKind::Limit;
    bool traySent = false;
};

struct TimerState {
    QMap<QString, TimerRule> rules;
    QList<Reminder> pending;
    QString image;
};

// Render durations without using time-of-day arithmetic.
QString durationText(int seconds);

class UsageTracker {
public:
    // Provide a read-only view for rendering and checkpointing.
    const TimerState &state() const { return data; }
    // Restore durable state without charging time while the monitor was off.
    void restore(const TimerState &saved);
    // Apply a change without resetting today's usage or reminder.
    void configure(const QString &id, const TimerRule &rule, QDate day);
    // Drop one rule and any undisplayed reminders for it.
    void remove(const QString &id);
    // Keep one pending popup per blocked app while another dialog is open.
    void queueRelaunch(const Reminder &reminder);
    // Include the first partial interval when Windows provides a process age.
    void observe(const QSet<QString> &running, QDateTime now, qint64 awakeMs,
                 const QHash<QString, qint64> &ageMs = {});
    // Store the relative name of the selected popup picture.
    void setImage(const QString &name) { data.image = name; changed = true; }
    // Consume one reminder only when it can be displayed.
    Reminder takeReminder();
    // Report whether there is a checkpoint to save.
    bool dirty() const { return changed; }
    // Mark a successful checkpoint.
    void saved() { changed = false; }
private:
    // Accumulate one day's eligible duration and queue a threshold crossing.
    void charge(const QString &id, TimerRule &rule, QDate day, qint64 ms);
    TimerState data;
    QSet<QString> previous;
    QSet<QString> newRules;
    QDateTime lastTime;
    qint64 lastAwake = 0;
    bool changed = false;
};
