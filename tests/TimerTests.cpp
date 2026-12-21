// Tests calendar rules, process intervals, recovery, and matching on Windows.
#include "timer/UsageTracker.h"
#include "storage/StateStore.h"
#include "windows/AppCatalog.h"
#include "windows/ProcessMonitor.h"
#include <QTest>
#include <QTemporaryDir>
#include <QFile>

class TimerTests : public QObject {
    Q_OBJECT
    // Fixed Monday for all simulated intervals.
    const QDate monday{2026, 12, 21};
    // The baseline is local noon on that Monday.
    const QDateTime start{monday, QTime(12, 0)};
    // Produce an hour-long rule without touching live settings.
    TimerRule hourly() const {
        TimerRule r;
        r.name = "Arcade";
        r.seconds = 3600;
        return r;
    }
private slots:
    // Charge from launch even between snapshots, without backdating a new rule.
    void launchBetweenSamples() {
        UsageTracker t;
        t.configure("game", hourly(), monday);
        t.observe({}, start, 0);
        t.observe({"game"}, start.addMSecs(250), 250, {{"game", 175}});
        QCOMPARE(t.state().rules["game"].usedMs, 175);
        t.configure("other", hourly(), monday);
        t.observe({"game","other"}, start.addMSecs(500), 500, {{"game",425},{"other",60000}});
        QCOMPARE(t.state().rules["game"].usedMs, 425);
        QCOMPARE(t.state().rules["other"].usedMs, 0);
        const auto midnight = monday.addDays(1).startOfDay();
        t.observe({}, midnight.addMSecs(-150), 750);
        t.observe({"game"}, midnight.addMSecs(100), 1000, {{"game",55}});
        QCOMPARE(t.state().rules["game"].usedMs, 55);
    }
    // Overlapping runs are counted once per application, independent of focus.
    void overlapping() {
        UsageTracker t;
        for (auto id : {"a", "b"}) t.configure(id, hourly(), monday);
        t.observe({"a","a","b"}, start, 0);
        t.observe({"a"}, start.addSecs(600), 600000);
        t.observe({}, start.addSecs(610), 610000);
        t.observe({}, start.addSecs(625), 625000);
        QCOMPARE(t.state().rules["a"].remaining(monday), 2990);
        QCOMPARE(t.state().rules["b"].remaining(monday), 3000);
    }
    // Verify the requested Monday/Wednesday example without waiting a week.
    void selectedDays() {
        UsageTracker t;
        auto r = hourly();
        r.schedule = {Mode::Weekly, {1, 3}, {}};
        t.configure("a", r, monday);
        t.observe({"a"}, start, 0);
        t.observe({}, start.addSecs(2400), 2400000);
        QCOMPARE(t.state().rules["a"].remaining(monday), 1200);
        t.observe({"a"}, start.addDays(1), 2410000);
        t.observe({}, start.addDays(1).addSecs(5000), 7410000);
        QCOMPARE(t.state().rules["a"].usedMs, 0);
        t.observe({"a"}, start.addDays(2), 7420000);
        QCOMPARE(t.state().rules["a"].remaining(monday.addDays(2)), 3600);
        QVERIFY(t.state().pending.isEmpty());
    }
    // A delayed timer crossing midnight must charge both dates separately.
    void midnight() {
        UsageTracker t;
        auto r = hourly();
        r.seconds = 2;
        t.configure("a", r, monday);
        const auto midnight = monday.addDays(1).startOfDay();
        t.observe({"a"}, midnight.addSecs(-3), 0);
        t.observe({"a"}, midnight.addSecs(1), 4000);
        QCOMPARE(t.state().pending.size(), 1);
        QCOMPARE(t.state().pending.first().day, monday);
        QCOMPARE(t.state().rules["a"].usedMs, 1000);
        t.observe({}, midnight.addSecs(2), 5000);
        QCOMPARE(t.state().pending.size(), 2);
    }
    // Sleeping for most of an hour must not burn a full allowance.
    void sleepAndClockJump() {
        UsageTracker t;
        t.configure("a", hourly(), monday);
        t.observe({"a"}, start, 0);
        t.observe({"a"}, start.addSecs(3601), 1000);
        t.observe({}, start.addSecs(-10), 2000);
        QCOMPARE(t.state().rules["a"].usedMs, 2000);
    }
    // Custom dates can cross a month and a year.
    void custom() {
        Schedule s{Mode::Custom, {}, {QDate(2026,12,31), QDate(2027,1,2)}};
        QVERIFY(s.valid());
        QVERIFY(s.applies(QDate(2027,1,2)));
        QVERIFY(!s.applies(QDate(2027,1,1)));
        s.dates.clear();
        QVERIFY(!s.valid());
        s.mode = Mode::Weekly;
        QVERIFY(!s.valid());
    }
    // Shortening a rule must not reset progress or send duplicate alerts.
    void editAndRemove() {
        UsageTracker t;
        auto r = hourly();
        t.configure("a", r, monday);
        t.observe({"a"}, start, 0);
        t.observe({"a"}, start.addSecs(4), 4000);
        r.seconds = 3;
        t.configure("a", r, monday);
        QCOMPARE(t.takeReminder().id, QString("a"));
        t.observe({"a"}, start.addSecs(20), 20000);
        QVERIFY(t.state().pending.isEmpty());
        t.remove("a");
        QVERIFY(t.state().rules.isEmpty());
        r.seconds = 0;
        t.configure("a", r, monday);
        QVERIFY(t.state().rules.isEmpty());
        QCOMPARE(durationText(18600), QString("05:10:00"));
    }
    // An extension permits launches again until the new allowance is consumed.
    void expiredRule() {
        UsageTracker t;
        auto r = hourly();
        r.seconds = 2;
        t.configure("a",r,monday);
        t.observe({"a"},start,0);
        t.observe({"a"},start.addSecs(2),2000);
        QVERIFY(t.state().rules["a"].exhausted(monday));
        QVERIFY(!t.state().rules["a"].exhausted(monday.addDays(1)));
        QCOMPARE(t.takeReminder().kind,ReminderKind::Limit);
        r.seconds = 5;
        t.configure("a",r,monday);
        QVERIFY(!t.state().rules["a"].exhausted(monday));
        t.observe({"a"},start.addSecs(5),5000);
        QCOMPARE(t.state().pending.size(),1);
        QCOMPARE(t.takeReminder().kind,ReminderKind::Limit);
        r.schedule = {Mode::Weekly,{2},{}};
        t.configure("a",r,monday);
        QVERIFY(!t.state().rules["a"].exhausted(monday));
    }
    // Relaunch alerts coalesce behind an open warning and survive a checkpoint.
    void relaunchQueue() {
        QTemporaryDir dir;
        StateStore store(dir.path());
        UsageTracker t;
        t.configure("a",hourly(),monday);
        t.queueRelaunch({"a","Arcade",3600,monday,ReminderKind::Closed});
        t.queueRelaunch({"a","Arcade",3600,monday,ReminderKind::Failed});
        QString error;
        QVERIFY(store.save(t.state(),error));
        TimerState saved;
        QVERIFY(store.load(saved,error));
        QCOMPARE(saved.pending.size(),1);
        QCOMPARE(saved.pending.first().kind,ReminderKind::Failed);
        t.remove("a");
        QVERIFY(t.state().pending.isEmpty());
    }
    // Restore progress and pending alerts, but never count time spent offline.
    void recovery() {
        QTemporaryDir dir;
        StateStore store(dir.path());
        UsageTracker t;
        auto r = hourly();
        r.schedule = {Mode::Custom, {}, {monday, monday.addDays(35)}};
        for (auto id : {"a","b"}) t.configure(id, r, monday);
        t.observe({"a","b"}, start, 0);
        t.observe({"a","b"}, start.addSecs(3601), 3601000);
        t.setImage("popup.png");
        QString error;
        QVERIFY2(store.save(t.state(), error), qPrintable(error));
        TimerState saved;
        QVERIFY2(store.load(saved, error), qPrintable(error));
        t.restore(saved);
        t.observe({"a"}, start.addSecs(7000), 7000000);
        QCOMPARE(t.state().rules["a"].usedMs, 3601000);
        QCOMPARE(t.state().rules["a"].schedule.dates, r.schedule.dates);
        QCOMPARE(t.state().pending.size(), 2);
        QCOMPARE(t.takeReminder().id, QString("a"));
        t.remove("b");
        QVERIFY(t.state().pending.isEmpty());
        QVERIFY(store.save(t.state(), error));
        QVERIFY(store.load(saved, error));
        t.restore(saved);
        t.observe({"a"}, start.addSecs(7100), 7100000);
        QVERIFY(t.state().pending.isEmpty());
    }
    // Corrupt data and failed writes leave existing files intact.
    void invalidStorage() {
        QTemporaryDir dir;
        QFile broken(dir.filePath("state.json"));
        QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("{oops");
        broken.close();
        QString error;
        TimerState saved;
        QVERIFY(!StateStore(dir.path()).load(saved, error));
        QVERIFY(!StateStore(broken.fileName()).save(saved, error));
        QVERIFY(!StateStore(dir.path()).saveImage(broken.fileName(), error));
        QVERIFY(broken.open(QIODevice::ReadOnly));
        QCOMPARE(broken.readAll(), QByteArray("{oops"));
    }
    // Match the actual test executable by full path, ignoring a same-name decoy.
    void realProcess() {
        const auto id = AppCatalog::pathId(QCoreApplication::applicationFilePath());
        const QString decoy = "exe:c:/other/timer_tests.exe";
        QVERIFY(!id.isEmpty());
        const auto sample = ProcessMonitor::sample({{id,"Timer tests"}, {decoy,"Other"}});
        QVERIFY(sample.valid);
        QVERIFY(sample.running.contains(id));
        QVERIFY(!sample.running.contains(decoy));
        QVERIFY(sample.pids.value(id).contains(QCoreApplication::applicationPid()));
    }
};

QTEST_GUILESS_MAIN(TimerTests)
#include "TimerTests.moc"
