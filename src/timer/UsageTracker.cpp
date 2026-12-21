// Implements running-time limits, expiry warnings and relaunch alerts.
// A caller supplies both the wall clock and an awake-only elapsed clock.
#include "UsageTracker.h"
#include <algorithm>

// Match one local date without interpreting a week as a shared budget.
bool Schedule::applies(QDate day) const {
    if (mode == Mode::Weekly) return weekdays.contains(day.dayOfWeek());
    if (mode == Mode::Custom) return dates.contains(day);
    return mode == Mode::Daily;
}

// Ensure each selectable mode can match at least one real date.
bool Schedule::valid() const {
    if (mode == Mode::Weekly)
        return !weekdays.isEmpty() && std::all_of(weekdays.begin(), weekdays.end(),
                                                   [](int d) { return d >= 1 && d <= 7; });
    if (mode == Mode::Custom)
        return !dates.isEmpty() && !dates.contains(QDate());
    return mode == Mode::Daily;
}

// Compute the displayed countdown with a fresh allowance on a different day.
int TimerRule::remaining(QDate day) const {
    return qMax(0, seconds - int((usageDay == day ? usedMs : 0) / 1000));
}

// Keep all three fields at least two digits wide.
QString durationText(int seconds) {
    return QStringLiteral("%1:%2:%3").arg(seconds / 3600, 2, 10, QChar('0'))
        .arg(seconds / 60 % 60, 2, 10, QChar('0')).arg(seconds % 60, 2, 10, QChar('0'));
}

// Never reconstruct time from a persisted wall timestamp.
void UsageTracker::restore(const TimerState &saved) {
    data = saved;
    previous.clear();
    newRules.clear();
    lastTime = {};
    changed = false;
}

// Replace only the user's settings when editing an existing timer.
void UsageTracker::configure(const QString &id, const TimerRule &rule, QDate day) {
    if (id.isEmpty() || !rule.schedule.valid() || rule.seconds <= 0 || rule.seconds > 86399)
        return;
    if (!data.rules.contains(id)) newRules.insert(id);
    auto &item = data.rules[id];
    item.name = rule.name;
    item.seconds = rule.seconds;
    item.schedule = rule.schedule;
    charge(id, item, day, 0);
    changed = true;
}

// Cancel queued reminders and forget previous process observations for this ID.
void UsageTracker::remove(const QString &id) {
    data.rules.remove(id);
    data.pending.removeIf([&](const Reminder &r) { return r.id == id; });
    previous.remove(id);
    newRules.remove(id);
    changed = true;
}

// Coalesce repeated attempts while preserving the initial warning and other apps.
void UsageTracker::queueRelaunch(const Reminder &reminder) {
    data.pending.removeIf([&](const Reminder &r) {
        return r.id == reminder.id && r.kind != ReminderKind::Limit && r.day == reminder.day;
    });
    data.pending.append(reminder);
    changed = true;
}

// Continue measuring after expiry so extending a limit retains actual usage.
void UsageTracker::charge(const QString &id, TimerRule &rule, QDate day, qint64 ms) {
    if (rule.usageDay != day) {
        rule.usageDay = day;
        rule.usedMs = 0;
        changed = true;
    }
    if (!rule.schedule.applies(day)) return;
    // Older profiles may have an earlier alert for a limit that was extended.
    if (rule.lastReminder == day && rule.remaining(day) > 0) {
        rule.lastReminder = {};
        changed = true;
    }
    if (ms > 0) {
        rule.usedMs += ms;
        changed = true;
    }
    if (rule.usedMs >= rule.seconds * 1000LL && rule.lastReminder != day) {
        rule.lastReminder = day;
        data.pending.append({id, rule.name, rule.seconds, day});
        changed = true;
    }
}

// Count a new process from creation, bounded by monitored awake time.
void UsageTracker::observe(const QSet<QString> &running, QDateTime now, qint64 awakeMs,
                           const QHash<QString, qint64> &ageMs) {
    const auto today = now.date();
    const auto elapsed = lastTime.isValid() ? qMax<qint64>(0, awakeMs - lastAwake) : 0;
    for (auto it = data.rules.begin(); it != data.rules.end(); ++it) {
        auto &rule = it.value();
        qint64 ms = previous.contains(it.key()) ? elapsed : 0;
        if (!ms && running.contains(it.key()) && !newRules.contains(it.key()))
            ms = qBound<qint64>(0, ageMs.value(it.key()), elapsed);
        if (ms && lastTime.date() < today) {
            // The awake clock bounds the charge even across suspended nights.
            const auto midnight = lastTime.date().addDays(1).startOfDay();
            const auto before = previous.contains(it.key())
                ? qBound<qint64>(0, lastTime.msecsTo(midnight), ms)
                : qBound<qint64>(0, ms - midnight.msecsTo(now), ms);
            if (before) charge(it.key(), rule, lastTime.date(), before);
            ms -= before;
        }
        charge(it.key(), rule, today, ms);
    }
    lastTime = now;
    lastAwake = awakeMs;
    previous = running;
    newRules.clear();
}

// Preserve FIFO order when several apps reach their limits in one sample.
Reminder UsageTracker::takeReminder() {
    changed = true;
    return data.pending.takeFirst();
}
