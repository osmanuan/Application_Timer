// Reads and writes a versioned JSON checkpoint and a managed popup image.
#include "StateStore.h"
#include <QDir>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

// Convert the stored ISO date into a date in the user's calendar.
static QDate readDate(const QJsonValue &value) {
    return QDate::fromString(value.toString(), Qt::ISODate);
}

// Restore known, unambiguous values only. Never replace an unreadable file.
bool StateStore::load(TimerState &target, QString &error) const {
    QFile file(QDir(root).filePath("state.json"));
    if (!file.exists()) { target = {}; return true; }
    if (!file.open(QIODevice::ReadOnly)) { error = file.errorString(); return false; }
    const auto doc = QJsonDocument::fromJson(file.readAll()).object();
    error = QStringLiteral("Cannot read saved timers. The original file is unchanged.\n") + file.fileName();
    if (doc["version"].toInt() != 1 || !doc["rules"].isArray() || !doc["pending"].isArray())
        return false;
    TimerState saved;
    if (doc["image"] == "popup.png") saved.image = "popup.png";
    for (const auto &v : doc["rules"].toArray()) {
        const auto obj = v.toObject();
        auto id = obj["id"].toString();
        TimerRule rule;
        rule.name = obj["name"].toString();
        rule.seconds = obj["limit"].toInt();
        rule.usageDay = readDate(obj["day"]);
        rule.usedMs = obj["usedMs"].toInteger(-1);
        rule.lastReminder = readDate(obj["notified"]);
        rule.schedule.mode = Mode(obj["mode"].toInt(-1));
        for (const auto &d : obj["weekdays"].toArray()) rule.schedule.weekdays.insert(d.toInt());
        for (const auto &d : obj["dates"].toArray()) rule.schedule.dates.insert(readDate(d));
        if (id.isEmpty() || saved.rules.contains(id) || rule.name.isEmpty() ||
            !rule.usageDay.isValid() || rule.seconds <= 0 || rule.seconds > 86399 ||
            rule.usedMs < 0 || rule.usedMs > 604800000 || !rule.schedule.valid()) return false;
        saved.rules.insert(id, rule);
    }
    for (const auto &v : doc["pending"].toArray()) {
        const auto obj = v.toObject();
        Reminder r{obj["id"].toString(), obj["name"].toString(), obj["limit"].toInt(), readDate(obj["day"])};
        const int kind = obj["kind"].toInt();
        if (kind < 0 || kind > int(ReminderKind::Failed)) return false;
        r.kind = ReminderKind(kind);
        if (!saved.rules.contains(r.id) || !r.day.isValid() || r.seconds <= 0 || r.seconds > 86399)
            return false;
        saved.pending.append(r);
    }
    target = saved;
    error.clear();
    return true;
}

// Write a complete replacement before committing over the last good checkpoint.
bool StateStore::save(const TimerState &state, QString &error) const {
    QJsonArray rules, pending;
    for (auto it = state.rules.cbegin(); it != state.rules.cend(); ++it) {
        const auto &rule = it.value();
        QJsonArray dates, weekdays;
        for (auto d : rule.schedule.dates) dates.append(d.toString(Qt::ISODate));
        for (int d : rule.schedule.weekdays) weekdays.append(d);
        rules.append(QJsonObject{{"id", it.key()}, {"name", rule.name}, {"limit", rule.seconds},
            {"mode", int(rule.schedule.mode)}, {"weekdays", weekdays}, {"dates", dates},
            {"day", rule.usageDay.toString(Qt::ISODate)}, {"usedMs", rule.usedMs},
            {"notified", rule.lastReminder.toString(Qt::ISODate)}});
    }
    for (const auto &r : state.pending)
        pending.append(QJsonObject{{"id", r.id}, {"name", r.name}, {"limit", r.seconds},
                                   {"day", r.day.toString(Qt::ISODate)}, {"kind", int(r.kind)}});
    const auto bytes = QJsonDocument(QJsonObject{{"version", 1}, {"rules", rules}, {"pending", pending},
                                                  {"image", state.image}}).toJson();
    QDir().mkpath(root);
    QSaveFile file(QDir(root).filePath("state.json"));
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}

// Store a bounded, auto-oriented PNG so the original can be moved later.
bool StateStore::saveImage(const QString &source, QString &error) const {
    QImageReader reader(source);
    reader.setAutoTransform(true);
    auto size = reader.size();
    if (size.isValid() && (size.width() > 1920 || size.height() > 1920))
        reader.setScaledSize(size.scaled(1920, 1920, Qt::KeepAspectRatio));
    auto picture = reader.read();
    if (picture.isNull()) { error = reader.errorString(); return false; }
    QDir().mkpath(root);
    QSaveFile output(imagePath());
    if (!output.open(QIODevice::WriteOnly) || !picture.save(&output, "PNG") || !output.commit()) {
        error = output.errorString();
        return false;
    }
    return true;
}

// Keep the selected image independent from the embedded application icon.
QString StateStore::imagePath() const {
    return QDir(root).filePath("popup.png");
}
