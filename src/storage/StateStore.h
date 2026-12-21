// Persists just the current usage totals, saved rules, and pending reminders.
#pragma once
#include "timer/UsageTracker.h"

class StateStore {
public:
    // Select the per-user directory or an isolated test directory.
    explicit StateStore(QString directory) : root(std::move(directory)) {}
    // Load into a temporary state and keep invalid data for recovery.
    bool load(TimerState &target, QString &error) const;
    // Checkpoint the entire state atomically.
    bool save(const TimerState &state, QString &error) const;
    // Copy a validated image into the application directory.
    bool saveImage(const QString &source, QString &error) const;
    // Resolve the managed image location without trusting external file paths.
    QString imagePath() const;
private:
    QString root;
};
