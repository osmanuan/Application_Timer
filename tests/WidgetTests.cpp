// Exercises the real Qt views, including screenshots with synthetic data.
// No test changes Windows startup, live timers, or the actual user profile.
#include "ui/TimerEditor.h"
#include "ui/MainWindow.h"
#include "notifications/Reminders.h"
#include "app/SingleInstance.h"
#include "app/AppController.h"
#include "storage/StateStore.h"
#include "windows/ShellIcon.h"
#include <QApplication>
#include <QFontDatabase>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QProcess>
#include <QListView>
#include <QScreen>
#include <QSignalSpy>
#include <QTest>
#include <QTemporaryDir>
#include <QTableView>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>

class WidgetTests : public QObject {
    Q_OBJECT
    // Fixed weekday example for the editor preview.
    TimerRule weekly() const {
        TimerRule r;
        r.name = "Arcade";
        r.seconds = 3600;
        r.schedule = {Mode::Weekly, {1,3}, {}};
        return r;
    }
    // Locate schedule controls by the same label that the user sees.
    QPushButton *button(QWidget &widget, const QString &text) {
        for (auto *b : widget.findChildren<QPushButton *>())
            if (b->text().trimmed() == text) return b;
        return nullptr;
    }
    // Render only when the caller asks for visual inspection.
    void preview(QWidget &widget, const QString &file) {
        QTest::qWait(55);
        if (qEnvironmentVariableIsSet("LIMIT_TIMER_PREVIEWS"))
            QVERIFY(widget.grab().save(file + ".png"));
    }
private slots:
    // Use the same fonts, icons, and theme as the release executable.
    void initTestCase() {
        if (QGuiApplication::platformName() == "offscreen") {
            const auto fonts = qEnvironmentVariable("WINDIR") + "/Fonts/";
            for (const auto *file : {"segoeui.ttf", "segoeuib.ttf", "seguisb.ttf"})
                QFontDatabase::addApplicationFont(fonts + file);
        }
        qApp->setStyle("Fusion");
        QFile f(":/theme.qss");
        QVERIFY(f.open(QIODevice::ReadOnly));
        qApp->setStyleSheet(QString::fromUtf8(f.readAll()));
        QIcon icon(":/icons/limit-timer.ico");
        QVERIFY(!icon.pixmap(32).isNull());
        qApp->setWindowIcon(icon);
    }
    // Shell bitmaps can use either row order. The upper pixel must stay red.
    void iconOrientation() {
        for (int h : {-2, 2}) {
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = 2;
            info.bmiHeader.biHeight = h;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            void *bits = nullptr;
            HBITMAP bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
            QVERIFY(bitmap && bits);
            auto *pixels = static_cast<QRgb *>(bits);
            const int top = h < 0 ? 0 : 2;
            pixels[top] = qRgb(255,0,0);
            pixels[top+1] = 0;
            pixels[2-top] = qRgb(0,0,255);
            pixels[3-top] = qRgb(0,255,0);
            const auto image = shellIconImage(bitmap);
            DeleteObject(bitmap);
            QCOMPARE(image.size(), QSize(2,2));
            QCOMPARE(image.pixel(0,0),qRgb(255,0,0));
            QCOMPARE(image.pixel(0,1),qRgb(0,0,255));
            QCOMPARE(image.pixel(1,0),QRgb(0));
        }
    }
    // An unavailable app must not appear in either tab or lose its saved rule.
    void availableAppsOnly() {
        UsageTracker tracker;
        tracker.configure("saved",weekly(),QDate::currentDate());
        AppListModel model(nullptr);
        model.setTracker(&tracker);
        model.setApps({{"","Help File",{}},{"available","Music",{}}});
        model.filter(false);
        QCOMPARE(model.rowCount(),1);
        QCOMPARE(model.item(0).id,QString("available"));
        model.filter(true);
        QCOMPARE(model.rowCount(),0);
        QVERIFY(tracker.state().rules.contains("saved"));
        model.setApps({{"saved","Arcade",{}},{"","Help File",{}}});
        model.filter(true);
        QCOMPARE(model.rowCount(),1);
        QCOMPARE(model.item(0).id,QString("saved"));
    }
    // Check the three input fields, keyboard changes and single weekday row.
    void weeklyEditor() {
        TimerEditor editor(weekly());
        editor.show();
        preview(editor,"weekly");
        QCOMPARE(editor.width(),416);
        auto fields = editor.findChildren<QLineEdit *>("digit");
        QCOMPARE(fields.size(), 3);
        QCOMPARE(fields[0]->text(), QString("01"));
        auto *save = button(editor, "Save");
        QVERIFY(save && save->isEnabled());
        auto *mon = button(editor,"T2");
        auto *wed = button(editor,"T4");
        QVERIFY(mon && wed && mon->isChecked() && wed->isChecked());
        QCOMPARE(mon->y(),button(editor,"CN")->y());
        mon->click();
        wed->click();
        QVERIFY(!save->isEnabled());
        button(editor,"CN")->click();
        fields[1]->setFocus();
        QTest::keyClick(fields[1],Qt::Key_Up);
        QVERIFY(save->isEnabled());
        save->click();
        QCOMPARE(editor.result(), int(QDialog::Accepted));
        QCOMPARE(editor.resultRule().seconds,3660);
        QCOMPARE(editor.resultRule().schedule.weekdays,QSet<int>({7}));
    }
    // Check that custom selections survive calendar navigation and mode switches.
    void calendar() {
        auto r = weekly();
        r.schedule.dates = {QDate(2026,12,21),QDate(2026,12,25),QDate(2027,1,5)};
        TimerEditor editor(r);
        editor.show();
        button(editor,"tùy chọn")->click();
        preview(editor,"custom");
        QCOMPARE(editor.width(),416);
        auto *calendar = editor.findChild<DatePicker *>();
        QVERIFY(calendar && calendar->isVisible());
        QCOMPARE(calendar->dates().size(),3);
        calendar->showNextMonth();
        calendar->clicked(QDate(2027,1,5));
        calendar->clicked(QDate(2027,1,7));
        button(editor,"mỗi ngày")->click();
        preview(editor,"daily");
        QVERIFY(!calendar->isVisible());
        QVERIFY(!button(editor,"T4")->isVisible());
        button(editor,"tùy chọn")->click();
        QVERIFY(editor.resultRule().schedule.dates.contains(QDate(2027,1,7)));
        QVERIFY(!editor.resultRule().schedule.dates.contains(QDate(2027,1,5)));
        button(editor,"Cancel")->click();
        QCOMPARE(editor.result(), int(QDialog::Rejected));
    }
    // Simulate a list with one unconfigured app and two saved limits.
    void mainWindow() {
        UsageTracker t;
        auto r = weekly();
        r.schedule.mode = Mode::Daily;
        auto now = QDateTime::currentDateTime();
        t.configure("one",r,now.date());
        r.name = "Music";
        r.seconds = 2700;
        t.configure("two",r,now.date());
        t.observe({"one"}, now, 0);
        t.observe({"one"}, now, 2400000);
        MainWindow window(&t);
        window.show();
        window.setApps({{"one","Arcade",{}},{"two","Music",{}},{"three","Reader",{}}});
        auto *list = window.findChild<QListView *>();
        QCOMPARE(list->model()->rowCount(),3);
        preview(window,"all");
        button(window,"Điều chỉnh")->click();
        QCOMPARE(list->model()->rowCount(),2);
        QSignalSpy edited(&window,&MainWindow::editRequested);
        list->setCurrentIndex(list->model()->index(0,0));
        list->setFocus();
        preview(window,"adjusted");
        const auto box = list->visualRect(list->currentIndex());
        QCOMPARE(box.height(),106);
        QVERIFY(!list->indexAt(box.bottomLeft()+QPoint(4,-10)).isValid());
        QTest::mouseClick(list->viewport(),Qt::LeftButton,Qt::NoModifier,box.center());
        QCOMPARE(edited.size(),1);
        edited.clear();
        QTest::keyClick(list,Qt::Key_Return);
        QCOMPARE(edited.size(),1);
        QCOMPARE(edited.first().first().toString(),QString("one"));
        t.remove("one");
        t.remove("two");
        window.updateTimers(true);
        QVERIFY(!list->isVisible());
        window.close();
        QVERIFY(!window.isVisible());
    }
    // Preserve name searches across tabs, timer updates and catalog refreshes.
    void searchApps() {
        UsageTracker tracker;
        auto rule = weekly();
        rule.name = "Music Studio";
        tracker.configure("two",rule,QDate::currentDate());
        MainWindow window(&tracker);
        window.show();
        const QList<AppInfo> apps = {{"one","Arcade",{}},{"two","Music Studio",{}},
                                     {"three","Video Studio",{}},{"","Studio Help",{}}};
        window.setApps(apps);
        auto *search = window.findChild<QLineEdit *>("appSearch");
        auto *list = window.findChild<QListView *>();
        QVERIFY(search && list);
        auto *model = list->model();
        QTRY_VERIFY(window.isActiveWindow());
        QTest::keyClick(&window,Qt::Key_F,Qt::ControlModifier);
        QVERIFY(search->hasFocus());
        QTest::keyClicks(search,"studio");
        QCOMPARE(model->rowCount(),2);
        preview(window,"search");
        button(window,"Điều chỉnh")->click();
        QCOMPARE(search->text(),QString("studio"));
        QCOMPARE(model->rowCount(),1);
        QCOMPARE(model->index(0,0).data().toString(),QString("Music Studio"));
        search->setText("  viDeO  ");
        QVERIFY(!list->isVisible());
        QVERIFY(window.findChild<QLabel *>("subtitle")->text().contains("No matching apps"));
        button(window,"All")->click();
        window.updateTimers();
        window.setApps(apps);
        QVERIFY(list->isVisible());
        QCOMPARE(model->rowCount(),1);
        QCOMPARE(model->index(0,0).data().toString(),QString("Video Studio"));
        search->setFocus();
        QTest::keyClick(search,Qt::Key_Escape);
        QCOMPARE(model->rowCount(),3);
        button(window,"Điều chỉnh")->click();
        search->setText("arcade");
        QCOMPARE(model->rowCount(),0);
        auto *clear = search->childAt(search->width()-14, search->height()/2);
        QVERIFY(qobject_cast<QToolButton *>(clear));
        QTest::mouseClick(clear,Qt::LeftButton);
        QVERIFY(search->text().isEmpty());
        QCOMPARE(model->rowCount(),1);
    }
    // A missing or invalid image does not prevent a centered reminder.
    void popup() {
        QTemporaryDir dir;
        StateStore store(dir.path());
        QString error;
        QVERIFY(store.saveImage(":/icons/limit-timer.png",error));
        QVERIFY(!store.saveImage(dir.filePath("missing.jpg"),error));
        QVERIFY(!QImage(store.imagePath()).isNull());
        const Reminder r{"one","Arcade",3600,QDate::currentDate()};
        auto *screen = QGuiApplication::primaryScreen();
        for (auto path : {store.imagePath(),QString()}) {
            auto *popup = new LimitPopup(r,path,screen);
            popup->show();
            preview(*popup,path.isEmpty() ? "text" : "picture");
            QVERIFY(button(*popup,"OK"));
            QVERIFY((popup->geometry().center()-screen->availableGeometry().center()).manhattanLength()<15);
            button(*popup,"OK")->click();
        }
    }
    // Verify an additional launch reopens, never owns, the active user session.
    void singleInstance() {
        QTemporaryDir dir;
        SingleInstance first(dir.path()), second(dir.path());
        QCOMPARE(first.start(false),SingleInstance::Primary);
        QSignalSpy signal(&first,&SingleInstance::showRequested);
        QCOMPARE(second.start(true),SingleInstance::Existing);
        QCOMPARE(second.start(false),SingleInstance::Existing);
        QTRY_COMPARE(signal.count(),1);
    }
    // Report aggregate counts and optionally preview only explicitly named apps.
    void windowsCatalog() {
        if (!qEnvironmentVariableIsSet("LIMIT_TIMER_CATALOG_TEST"))
            QSKIP("Requires an interactive Windows account");
        const auto apps = AppCatalog::discover();
        int paths=0, packages=0, icons=0;
        QSet<QString> ids;
        for (const auto &app : apps) {
            QVERIFY(!app.id.isEmpty());
            QVERIFY(!ids.contains(app.id));
            ids.insert(app.id);
            if (app.id.startsWith("exe:")) ++paths;
            if (app.id.startsWith("app:")) ++packages;
            if (!app.icon.isNull()) ++icons;
        }
        qInfo("Catalog: %d entries, %d desktop, %d packaged, %d with icons",int(apps.size()),paths,packages,icons);
        QVERIFY(!apps.isEmpty());
        QVERIFY(paths > 0);
        QVERIFY(icons > 0);
        const auto names = qEnvironmentVariable("LIMIT_TIMER_PREVIEW_NAMES").split(';',Qt::SkipEmptyParts);
        if (!names.isEmpty() && qEnvironmentVariableIsSet("LIMIT_TIMER_PREVIEWS")) {
            QList<AppInfo> selected;
            for (const auto &app : apps)
                if (names.contains(app.name)) selected.append(app);
            UsageTracker tracker;
            MainWindow window(&tracker);
            window.resize(660, 155 + selected.size()*106);
            window.show();
            window.setApps(selected);
            preview(window,"catalog-preview");
        }
    }
private:
    // Start a harmless copy of the fixture at a simulated installation path.
    bool startFixture(QProcess &child, const QString &path) {
        const auto fixture = QCoreApplication::applicationDirPath() + "/process_fixture.exe";
        if (!QDir().mkpath(QFileInfo(path).path()) || !QFile::copy(fixture,path)) return false;
        child.start(path, QStringList{});
        return child.waitForStarted();
    }
private slots:
    // Follow a real Windows handoff while ignoring helpers and another installation.
    void launcherHandoff() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto root = dir.filePath("SilverPalaceLauncherGlobal/");
        const auto id = AppCatalog::pathId(root + "Launcher.exe");
        const QHash<QString,QString> targets{{id,"Silver Palace"}};
        QProcess stub, launcher, client, shipping, helper, decoy;
        QVERIFY(startFixture(helper,root + "1.2.3/SilverPalaceMonitorGlobal.exe"));
        QVERIFY(startFixture(decoy,dir.filePath("SilverPalaceLauncherGlobal-copy/SilverPalaceClient.exe")));
        QVERIFY(ProcessMonitor::sample(targets).running.isEmpty());
        QVERIFY(startFixture(stub,root + "Launcher.exe"));
        QVERIFY(ProcessMonitor::sample(targets).running.contains(id));
        stub.closeWriteChannel();
        QVERIFY(stub.waitForFinished());
        QVERIFY(startFixture(launcher,root + "1.2.3/SilverPalaceLauncherGlobal.exe"));
        QVERIFY(ProcessMonitor::sample(targets).pids.value(id).contains(launcher.processId()));
        QVERIFY(startFixture(client,root + "Silver Palace/SilverPalaceClient.exe"));
        launcher.closeWriteChannel();
        QVERIFY(launcher.waitForFinished());
        QVERIFY(ProcessMonitor::sample(targets).pids.value(id).contains(client.processId()));
        QVERIFY(startFixture(shipping,root + "Silver Palace/SilverPalace/Binaries/Win64/SilverPalaceClient-Win64-Shipping.exe"));
        const auto overlap = ProcessMonitor::sample(targets);
        QCOMPARE(overlap.running.size(),1);
        QCOMPARE(overlap.pids.value(id).size(),2);
        QVERIFY(overlap.ageMs.contains(id));
        client.closeWriteChannel();
        QVERIFY(client.waitForFinished());
        QVERIFY(ProcessMonitor::sample(targets).pids.value(id).contains(shipping.processId()));
        shipping.closeWriteChannel();
        QVERIFY(shipping.waitForFinished());
        QVERIFY(ProcessMonitor::sample(targets).running.isEmpty());
        for (auto *p : {&helper,&decoy}) {
            p->closeWriteChannel();
            QVERIFY(p->waitForFinished());
        }
    }
    // Test an expired saved rule, a same-name decoy and repeated launches.
    void expiredRelaunch() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath("game/Game.exe");
        const auto id = AppCatalog::pathId(path);
        QProcess original, decoy;
        QVERIFY(startFixture(original,path));
        QVERIFY(startFixture(decoy,dir.filePath("other/Game.exe")));
        const auto sample = ProcessMonitor::sample({{id,"Game"}});
        QVERIFY(sample.instances.contains(original.processId()));
        auto stale = sample;
        ++stale.instances[original.processId()].created;
        QCOMPARE(ProcessMonitor::closeRelaunches(id,1,{},stale),ProcessMonitor::CloseResult::None);
        TimerState initial;
        auto &rule = initial.rules[id];
        rule.name = "Game";
        rule.seconds = 1;
        rule.usedMs = 1000;
        rule.usageDay = rule.lastReminder = QDate::currentDate();
        AppController controller(dir.path(),initial,false);
        QTest::qWait(400);
        QCOMPARE(original.state(),QProcess::Running);
        original.closeWriteChannel();
        QVERIFY(original.waitForFinished());
        for (int i = 0; i < 2; ++i) {
            QProcess child;
            child.start(path,QStringList{});
            QVERIFY(child.waitForStarted());
            QTRY_COMPARE_WITH_TIMEOUT(child.state(),QProcess::NotRunning,2500);
            QCOMPARE(child.exitCode(),1);
            QCOMPARE(decoy.state(),QProcess::Running);
        }
        decoy.closeWriteChannel();
        QVERIFY(decoy.waitForFinished());
        for (auto *w : QApplication::topLevelWidgets())
            if (w->objectName()=="popup") w->close();
    }
    // Verify alerts for a direct executable and for a client launched later.
    void liveCountdown_data() {
        QTest::addColumn<bool>("handoff");
        QTest::newRow("direct") << false;
        QTest::newRow("game-client") << true;
    }
    // Bind the monitor to a live process and exercise delivery in a test profile.
    void liveCountdown() {
        if (!qEnvironmentVariableIsSet("LIMIT_TIMER_CATALOG_TEST"))
            QSKIP("Requires an unlocked interactive Windows account");
        QTemporaryDir dir;
        QFETCH(bool,handoff);
        QProcess client;
        const auto id = AppCatalog::pathId(handoff ? dir.filePath("Launcher.exe")
                                                   : QCoreApplication::applicationFilePath());
        TimerRule rule;
        rule.name = handoff ? "Silver Palace" : "Timer verification";
        rule.seconds = 2;
        rule.usageDay = QDate::currentDate();
        TimerState state;
        state.rules.insert(id, rule);
        const bool lastWindow = qApp->quitOnLastWindowClosed();
        qApp->setQuitOnLastWindowClosed(false);
        AppController controller(dir.path(),state,false);
        if (handoff) {
            QTest::qWait(400);
            QVERIFY(startFixture(client,dir.filePath("Silver Palace/SilverPalaceClient-Win64-Shipping.exe")));
        }
        auto findReminder = []() -> QDialog * {
            for (auto *w : QApplication::topLevelWidgets())
                if (w->objectName()=="popup" && w->isVisible()) return qobject_cast<QDialog *>(w);
            return nullptr;
        };
        QTRY_VERIFY_WITH_TIMEOUT(findReminder() != nullptr, 7000);
        if (handoff) {
            QTest::qWait(350);
            QCOMPARE(client.state(),QProcess::Running);
            client.closeWriteChannel();
            QVERIFY(client.waitForFinished());
            // Reopen before acknowledging the first popup.
            client.start();
            QVERIFY(client.waitForStarted());
            QTRY_COMPARE_WITH_TIMEOUT(client.state(),QProcess::NotRunning,2500);
            QCOMPARE(client.exitCode(),1);
        }
        auto *popup = findReminder();
        QVERIFY(button(*popup,"OK"));
        button(*popup,"OK")->click();
        if (handoff) {
            QTRY_VERIFY(findReminder());
            auto *blocked = findReminder();
            QVERIFY(blocked->findChild<QLabel *>("title")->text().contains("App closed"));
            button(*blocked,"OK")->click();
        }
        QTest::qWait(1200);
        QVERIFY(!findReminder());
        QString error;
        TimerState restored;
        QVERIFY(StateStore(dir.path()).load(restored,error));
        QVERIFY(restored.rules.value(id).usedMs >= 2000);
        QCOMPARE(restored.rules.value(id).lastReminder, QDate::currentDate());
        QVERIFY(restored.pending.isEmpty());
        qApp->setQuitOnLastWindowClosed(lastWindow);
    }
};
QTEST_MAIN(WidgetTests)
#include "WidgetTests.moc"
