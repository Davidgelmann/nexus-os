#include "dockmodel.h"
#include "faketasks.h"

#include <QGuiApplication>
#include <QSignalSpy>

using namespace Qt::StringLiterals;
using Tasks = TaskManager::AbstractTasksModel;

class TestDockModel : public QObject
{
    Q_OBJECT

private:
    static QStringList keys(const DockModel &model)
    {
        QStringList result;
        for (int slot = 0; !model.keyAt(slot).isEmpty(); ++slot) {
            result.append(model.keyAt(slot));
        }
        return result;
    }
    static QVariant value(const DockModel &model, int row, DockModel::Role role) { return model.index(row).data(role); }
    static QStringList actions(const DockModel &model, const QString &key)
    {
        QStringList result;
        const QList<DockMenuEntry> menu = model.menu(key);
        for (const DockMenuEntry &entry : menu) {
            result.append(entry.action);
        }
        return result;
    }
    static void process() { QCoreApplication::processEvents(); }

private Q_SLOTS:
    void testDesktopIds()
    {
        QCOMPARE(nexus::launcherUrl(u"org.kde.dolphin"_s), u"applications:org.kde.dolphin.desktop"_s);
        QCOMPARE(nexus::launcherUrl(u"foot.desktop"_s), u"applications:foot.desktop"_s);
        QCOMPARE(nexus::desktopId(QUrl(u"applications:firefox_firefox.desktop"_s)), u"firefox_firefox"_s);
        QCOMPARE(nexus::desktopId(QUrl(u"file:///usr/bin/program"_s)), QString());
        QCOMPARE(nexus::desktopId(QUrl()), QString());
        QVERIFY(nexus::isInstalled(u"a"_s));
        QVERIFY(!nexus::isInstalled(u"missing"_s));
    }

    void testMergePinnedApps_data()
    {
        QTest::addColumn<QStringList>("stored");
        QTest::addColumn<QStringList>("before");
        QTest::addColumn<QStringList>("after");
        QTest::addColumn<QStringList>("result");

        const QStringList abc{u"a"_s, u"b"_s, u"c"_s};
        QTest::newRow("same") << abc << abc << abc << abc;
        QTest::newRow("reordered") << abc << abc << QStringList{u"c"_s, u"a"_s, u"b"_s}
                                   << QStringList{u"c"_s, u"a"_s, u"b"_s};
        QTest::newRow("missing follows its neighbour")
            << QStringList{u"a"_s, u"x"_s, u"b"_s} << QStringList{u"a"_s, u"b"_s} << QStringList{u"b"_s, u"a"_s}
            << QStringList{u"b"_s, u"a"_s, u"x"_s};
        QTest::newRow("missing at the front")
            << QStringList{u"x"_s, u"y"_s, u"a"_s} << QStringList{u"a"_s} << QStringList{u"a"_s, u"b"_s}
            << QStringList{u"x"_s, u"y"_s, u"a"_s, u"b"_s};
        QTest::newRow("neighbour unpinned") << QStringList{u"a"_s, u"b"_s, u"x"_s} << QStringList{u"a"_s, u"b"_s}
                                            << QStringList{u"a"_s} << QStringList{u"a"_s, u"x"_s};
        QTest::newRow("all unpinned") << QStringList{u"a"_s, u"x"_s} << QStringList{u"a"_s} << QStringList{}
                                      << QStringList{u"x"_s};
    }
    void testMergePinnedApps()
    {
        QFETCH(QStringList, stored);
        QFETCH(QStringList, before);
        QFETCH(QStringList, after);
        QTEST(nexus::mergePinnedApps(stored, before, after), "result");
    }

    void testPinnedComeFirstInTheOrderOfTheSettings()
    {
        FakeTasks tasks;
        tasks.addWindow(u"d"_s, u"D"_s);
        tasks.addLauncher(u"a"_s);
        tasks.addLauncher(u"b"_s);
        DockModel model(&tasks, &tasks);
        model.setPinnedApps({u"b"_s, u"missing"_s, u"a"_s});
        QCOMPARE(keys(model), (QStringList{u"b"_s, u"a"_s, u"d"_s}));
        QCOMPARE(model.pinnedCount(), 2);
        QCOMPARE(model.runningCount(), 1);
        QCOMPARE(model.pinnedApps(), (QStringList{u"b"_s, u"missing"_s, u"a"_s}));
    }

    void testOneEntryFromLauncherToWindow()
    {
        FakeTasks tasks;
        tasks.addLauncher(u"a"_s);
        DockModel model(&tasks, &tasks);
        model.setPinnedApps({u"a"_s});
        const QPersistentModelIndex entry(model.index(0));
        QSignalSpy removed(&model, &QAbstractItemModel::rowsRemoved);
        QCOMPARE(value(model, 0, DockModel::WindowCountRole).toInt(), 0);

        tasks.addStartup(u"a"_s);
        tasks.removeRow(0);
        process();
        QCOMPARE(value(model, 0, DockModel::StartingRole).toBool(), true);

        QStandardItem *window = tasks.addWindow(u"a"_s, u"A"_s);
        tasks.removeRow(0);
        window->setData(true, Tasks::IsActive);
        process();
        QCOMPARE(value(model, 0, DockModel::StartingRole).toBool(), false);
        QCOMPARE(value(model, 0, DockModel::WindowCountRole).toInt(), 1);
        QCOMPARE(value(model, 0, DockModel::ActiveRole).toBool(), true);
        QVERIFY(entry.isValid());
        QCOMPARE(removed.count(), 0);
    }

    void testEntriesLeaveAfterTheirAnimation()
    {
        FakeTasks tasks;
        tasks.addWindow(u"a"_s, u"A"_s);
        tasks.addWindow(u"b"_s, u"B"_s);
        DockModel model(&tasks, &tasks);
        model.setLeaveDuration(50);
        process();
        QCOMPARE(model.rowCount(), 2);

        tasks.removeRow(0);
        process();
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(value(model, 0, DockModel::LeavingRole).toBool(), true);
        QCOMPARE(value(model, 0, DockModel::SlotRole).toInt(), -1);
        QCOMPARE(keys(model), QStringList{u"b"_s});
        QCOMPARE(model.runningCount(), 1);
        QTRY_COMPARE(model.rowCount(), 1);
        QCOMPARE(value(model, 0, DockModel::KeyRole).toString(), u"b"_s);
    }

    void testClickOnOneWindow()
    {
        FakeTasks tasks;
        tasks.addLauncher(u"a"_s);
        DockModel model(&tasks, &tasks);
        model.setPinnedApps({u"a"_s});
        model.activate(u"a"_s);
        QCOMPARE(tasks.requests, QStringList{u"activate: a"_s});

        tasks.clear();
        tasks.requests.clear();
        tasks.addStartup(u"a"_s);
        process();
        model.activate(u"a"_s);
        QCOMPARE(tasks.requests, QStringList{});

        tasks.clear();
        QStandardItem *window = tasks.addWindow(u"a"_s, u"A"_s);
        process();
        model.activate(u"a"_s);
        window->setData(true, Tasks::IsActive);
        process();
        model.activate(u"a"_s);
        QCOMPARE(tasks.requests, (QStringList{u"activate: A"_s, u"minimize: A"_s}));
    }

    void testClickOnSeveralWindows()
    {
        FakeTasks tasks;
        QStandardItem *group = tasks.addGroup(u"a"_s);
        QStandardItem *first = tasks.addWindow(u"a"_s, u"1"_s, group);
        QStandardItem *second = tasks.addWindow(u"a"_s, u"2"_s, group);
        QStandardItem *third = tasks.addWindow(u"a"_s, u"3"_s, group);
        first->setData(QTime(10, 0), Tasks::LastActivated);
        second->setData(QTime(12, 0), Tasks::LastActivated);
        third->setData(QTime(11, 0), Tasks::LastActivated);
        DockModel model(&tasks, &tasks);
        process();
        QCOMPARE(value(model, 0, DockModel::WindowCountRole).toInt(), 3);

        model.activate(u"a"_s);
        QCOMPARE(tasks.requests, QStringList{u"activate: 2"_s});
        third->setData(true, Tasks::IsActive);
        process();
        model.activate(u"a"_s);
        model.cycle(u"a"_s, -1);
        QCOMPARE(tasks.requests.mid(1), (QStringList{u"activate: 1"_s, u"activate: 2"_s}));

        first->setData(true, Tasks::IsDemandingAttention);
        third->setData(false, Tasks::IsActive);
        process();
        QCOMPARE(value(model, 0, DockModel::AttentionRole).toBool(), true);
        model.activate(u"a"_s);
        QCOMPARE(tasks.requests.last(), u"activate: 1"_s);
    }

    void testPinAndUnpin()
    {
        FakeTasks tasks;
        tasks.addWindow(u"a"_s, u"A"_s);
        tasks.addWindow(u"b"_s, u"B"_s);
        tasks.addWindow(u"tool"_s, u"T"_s);
        DockModel model(&tasks, &tasks);
        // Stands for the settings.
        connect(&model, &DockModel::pinnedAppsEdited, &model, &DockModel::setPinnedApps);
        model.setPinnedApps({u"missing"_s});
        model.trigger(u"b"_s, u"pin"_s, {});
        QCOMPARE(model.pinnedApps(), (QStringList{u"missing"_s, u"b"_s}));
        QCOMPARE(keys(model), (QStringList{u"b"_s, u"a"_s, u"program:tool"_s}));
        // It cannot be started again without a desktop file.
        model.trigger(u"program:tool"_s, u"pin"_s, {});
        QVERIFY(!actions(model, u"program:tool"_s).contains(u"pin"_s));
        QCOMPARE(model.pinnedCount(), 1);

        model.trigger(u"b"_s, u"pin"_s, {});
        QCOMPARE(model.pinnedApps(), QStringList{u"missing"_s});
        QCOMPARE(keys(model), (QStringList{u"b"_s, u"a"_s, u"program:tool"_s}));
    }

    void testDrag()
    {
        FakeTasks tasks;
        tasks.addLauncher(u"a"_s);
        tasks.addLauncher(u"b"_s);
        tasks.addWindow(u"c"_s, u"C"_s);
        tasks.addWindow(u"d"_s, u"D"_s);
        DockModel model(&tasks, &tasks);
        QSignalSpy edited(&model, &DockModel::pinnedAppsEdited);
        model.setPinnedApps({u"a"_s, u"missing"_s, u"b"_s});

        // Without beginMove() nothing moves.
        model.moveTo(u"a"_s, 1);
        QCOMPARE(keys(model), (QStringList{u"a"_s, u"b"_s, u"c"_s, u"d"_s}));

        // Pinned ones stay among themselves.
        model.beginMove(u"a"_s);
        model.moveTo(u"a"_s, 3);
        QCOMPARE(keys(model), (QStringList{u"b"_s, u"a"_s, u"c"_s, u"d"_s}));
        QCOMPARE(edited.count(), 0);
        model.finishMove(true);
        QCOMPARE(edited.takeFirst().first().toStringList(), (QStringList{u"b"_s, u"a"_s, u"missing"_s}));
        model.setPinnedApps({u"b"_s, u"a"_s, u"missing"_s});

        // A cancelled drag leaves everything as it was.
        model.beginMove(u"b"_s);
        model.moveTo(u"b"_s, 1);
        model.finishMove(false);
        QCOMPARE(keys(model), (QStringList{u"b"_s, u"a"_s, u"c"_s, u"d"_s}));

        // The order of the others is not saved.
        model.beginMove(u"d"_s);
        model.moveTo(u"d"_s, 2);
        model.finishMove(true);
        QCOMPARE(keys(model), (QStringList{u"b"_s, u"a"_s, u"d"_s, u"c"_s}));
        QCOMPARE(edited.count(), 0);

        // Among the pinned ones a running application becomes pinned.
        model.beginMove(u"c"_s);
        model.moveTo(u"c"_s, 1);
        QCOMPARE(model.pinnedCount(), 3);
        model.finishMove(true);
        QCOMPARE(edited.takeFirst().first().toStringList(), (QStringList{u"b"_s, u"c"_s, u"a"_s, u"missing"_s}));
    }

    void testMenu()
    {
        FakeTasks tasks;
        tasks.addLauncher(u"a"_s);
        DockModel model(&tasks, &tasks);
        model.setPinnedApps({u"a"_s});
        QCOMPARE(actions(model, u"a"_s), (QStringList{u"application"_s, u"new"_s, u"pin"_s}));

        QStandardItem *group = tasks.addGroup(u"b"_s);
        tasks.addWindow(u"b"_s, u"1"_s, group);
        QStandardItem *second = tasks.addWindow(u"b"_s, u" two\nlines "_s, group);
        process();
        // The application has its own "new-window" action.
        QCOMPARE(actions(model, u"b"_s),
                 (QStringList{u"window"_s, u"window"_s, u"application"_s, u"pin"_s, u"minimize"_s, u"close"_s}));
        QCOMPARE(model.menu(u"b"_s).at(1).text, u"two lines"_s);

        QSignalSpy application(&model, &DockModel::applicationActionRequested);
        model.trigger(u"b"_s, u"application"_s, u"new-window"_s);
        QCOMPARE(application.count(), 1);
        second->setData(true, Tasks::IsMinimized);
        process();
        model.trigger(u"b"_s, u"minimize"_s, {});
        model.trigger(u"b"_s, u"desktop"_s, u"id"_s);
        model.trigger(u"b"_s, u"close"_s, {});
        model.trigger(u"b"_s, u"window"_s, u"gone"_s);
        model.trigger(u"unknown"_s, u"close"_s, {});
        QCOMPARE(tasks.requests, (QStringList{u"minimize: 1"_s, u"desktop id: 1"_s, u"desktop id:  two\nlines "_s,
                                              u"close: 1"_s, u"close:  two\nlines "_s}));
    }

    void testDesktopsInMenu()
    {
        const nexus::MenuWindow window{.id = u"w"_s, .desktops = {u"2"_s}};
        const QList<nexus::MenuDesktop> desktops{{u"1"_s, u"One"_s}, {u"2"_s, u"Two"_s}};
        const auto checked = [](const QList<DockMenuEntry> &menu) {
            QStringList result;
            for (const DockMenuEntry &entry : menu) {
                if (entry.action == u"desktop"_s && entry.checked) {
                    result.append(entry.text);
                }
            }
            return result;
        };
        QCOMPARE(checked(nexus::buildMenu({.desktopId = {}, .windows = {window}, .desktops = desktops})),
                 QStringList{u"Two"_s});
        nexus::MenuWindow everywhere = window;
        everywhere.onAllDesktops = true;
        QCOMPARE(checked(nexus::buildMenu({.desktopId = {}, .windows = {everywhere}, .desktops = desktops})),
                 QStringList{u"All desktops"_s});
        const auto single = nexus::buildMenu({.desktopId = {}, .windows = {window}, .desktops = {desktops.first()}});
        QVERIFY(std::none_of(single.cbegin(), single.cend(), [](const auto &entry) { return entry.expandable; }));
    }

    void testDroppedFiles()
    {
        FakeTasks tasks;
        tasks.addLauncher(u"a"_s);
        DockModel model(&tasks, &tasks);
        model.setPinnedApps({u"a"_s});
        model.openUrls(u"a"_s, {});
        model.openUrls(u"a"_s, {QUrl(u"file:///tmp/x"_s)});
        QCOMPARE(tasks.requests, QStringList{u"open file:///tmp/x: a"_s});
    }
};

int main(int argc, char *argv[])
{
    const FakeApplications applications;
    QGuiApplication app(argc, argv);
    TestDockModel test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_dockmodel.moc"
