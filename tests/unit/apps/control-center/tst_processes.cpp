#include "fixture.h"
#include "processcontrol.h"
#include "processmodel.h"
#include "processrole.h"
#include "procparser.h"
#include "systemsample.h"

#include <QAbstractItemModelTester>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <csignal>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace
{

QByteArray statLine(int pid, const QByteArray &name, quint64 ticks, quint64 start, uint flags = 0)
{
    return QByteArray::number(pid) + " (" + name + ") S 1 1 1 0 -1 " + QByteArray::number(flags) + " 0 0 0 0 " +
           QByteArray::number(ticks) + " 0 0 0 20 0 1 0 " + QByteArray::number(start) + " 1000 10 0\n";
}

QByteArray statusFile(uint user, int kilobytes)
{
    const QByteArray id = QByteArray::number(user);
    return "Name:\tx\nUid:\t" + id + '\t' + id + '\t' + id + '\t' + id + "\nVmRSS:\t  " +
           QByteArray::number(kilobytes) + " kB\n";
}

Process process(int pid, const QString &name, double processor, quint64 memory, bool own = true)
{
    return {.key = {.pid = pid, .startTime = 1},
            .name = name,
            .user = own ? u"me"_s : u"root"_s,
            .own = own,
            .processor = processor,
            .memory = memory};
}

QStringList names(const ProcessModel &model)
{
    QStringList result;
    for (int row = 0; row < model.rowCount(); ++row) {
        result.append(model.data(model.index(row), ProcessModel::NameRole).toString());
    }
    return result;
}

quint64 startTime(qint64 pid)
{
    const auto stat = procparser::processStat(readFile("/proc/"_L1 + QString::number(pid) + "/stat"_L1));
    return stat ? stat->startTime : 0;
}

} // namespace

/// Reading, sorting and ending processes.
class TestProcesses : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void parsesStat_data()
    {
        QTest::addColumn<QByteArray>("line");
        QTest::addColumn<bool>("valid");
        QTest::addColumn<QString>("name");
        QTest::newRow("plain") << statLine(7, "bash", 5, 9) << true << u"bash"_s;
        QTest::newRow("spaces") << statLine(7, "Web Content", 5, 9) << true << u"Web Content"_s;
        QTest::newRow("brackets") << statLine(7, "a) S 1 (b", 5, 9) << true << u"a) S 1 (b"_s;
        QTest::newRow("only brackets") << statLine(7, ")(", 5, 9) << true << u")("_s;
        QTest::newRow("line break") << statLine(7, "a\nb", 5, 9) << true << u"a b"_s;
        QTest::newRow("empty name") << statLine(7, "", 5, 9) << true << QString();
        QTest::newRow("empty") << QByteArray() << false << QString();
        QTest::newRow("cut off") << QByteArray("7 (bash) S 1 1") << false << QString();
        QTest::newRow("no name") << QByteArray("7 bash S 1 1") << false << QString();
        QTest::newRow("no number") << statLine(7, "bash", 5, 9).replace(0, 1, "x") << false << QString();
    }

    void parsesStat()
    {
        QFETCH(const QByteArray, line);
        QFETCH(const bool, valid);
        QFETCH(const QString, name);
        const auto stat = procparser::processStat(line);
        QCOMPARE(stat.has_value(), valid);
        if (stat) {
            QCOMPARE(stat->pid, 7);
            QCOMPARE(stat->name, name);
            QCOMPARE(stat->state, 'S');
            QCOMPARE(stat->ticks, 5U);
            QCOMPARE(stat->startTime, 9U);
        }
    }

    void completesCutNames()
    {
        QCOMPARE(procparser::fullName(u"gnome-terminal-"_s, QByteArray("/usr/libexec/gnome-terminal-server\0--x", 38)),
                 u"gnome-terminal-server"_s);
        QCOMPARE(procparser::fullName(u"bash"_s, QByteArray("/bin/bash-other\0", 16)), u"bash"_s);
        QCOMPARE(procparser::fullName(u"123456789012345"_s, {}), u"123456789012345"_s);
        QCOMPARE(procparser::fullName(u"123456789012345"_s, "python3"), u"123456789012345"_s);
    }

    void readsFixture()
    {
        const QTemporaryDir folder;
        const QString proc = folder.path();
        QVERIFY(writeFixture(proc, u"stat"_s, "cpu  1000 0 0 0\n"));
        QVERIFY(writeFixture(proc, u"10/stat"_s, statLine(10, "my (odd) app", 100, 5)));
        QVERIFY(writeFixture(proc, u"10/status"_s, statusFile(getuid(), 2048)));
        QVERIFY(writeFixture(proc, u"11/stat"_s, statLine(11, "other", 50, 5)));
        QVERIFY(writeFixture(proc, u"11/status"_s, statusFile(getuid() + 54321, 1)));
        QVERIFY(writeFixture(proc, u"12/stat"_s, statLine(12, "kworker/0:1", 50, 5, 0x00200000)));
        QVERIFY(writeFixture(proc, u"12/status"_s, statusFile(0, 0)));
        // Ended, but its parent has not noticed yet.
        QVERIFY(writeFixture(proc, u"15/stat"_s, statLine(15, "defunct", 1, 5).replace(") S", ") Z")));
        QVERIFY(writeFixture(proc, u"15/status"_s, statusFile(getuid(), 0)));
        // Ended between listing and reading.
        QVERIFY(QDir(proc).mkdir(u"13"_s));
        QVERIFY(writeFixture(proc, u"sys/stat"_s, statLine(14, "no", 1, 1)));

        const ProcessList before = readProcesses(proc);
        QCOMPARE(before.processes.size(), 2);
        const Process &mine = before.processes[0].key.pid == 10 ? before.processes[0] : before.processes[1];
        const Process &other = before.processes[0].key.pid == 10 ? before.processes[1] : before.processes[0];
        QCOMPARE(mine.name, u"my (odd) app"_s);
        QCOMPARE(mine.memory, 2048U * 1024);
        QVERIFY(mine.own);
        QVERIFY(!other.own);
        QCOMPARE(other.user, QString::number(getuid() + 54321));

        QVERIFY(writeFixture(proc, u"stat"_s, "cpu  1400 0 0 600\n"));
        QVERIFY(writeFixture(proc, u"10/stat"_s, statLine(10, "my (odd) app", 350, 5)));
        // The same number, but another process.
        QVERIFY(writeFixture(proc, u"11/stat"_s, statLine(11, "other", 900, 6)));
        ProcessList after = readProcesses(proc);
        compareProcesses(before, after);
        for (const Process &process : std::as_const(after.processes)) {
            QCOMPARE(process.processor, process.key.pid == 10 ? 0.25 : 0.0);
        }
    }

    void sortsAndFilters()
    {
        ProcessModel model;
        const QAbstractItemModelTester tester(&model);
        model.setProcesses({.processes = {process(1, u"beta"_s, 0.1, 30), process(2, u"Alpha"_s, 0.3, 10),
                                          process(3, u"gamma"_s, 0.1, 20), process(4, u"rooted"_s, 0.9, 99, false)}});
        QCOMPARE(names(model), (QStringList{u"Alpha"_s, u"beta"_s, u"gamma"_s}));
        model.sortBy(ProcessModel::Memory);
        QCOMPARE(names(model), (QStringList{u"beta"_s, u"gamma"_s, u"Alpha"_s}));
        model.sortBy(ProcessModel::Memory);
        QCOMPARE(names(model), (QStringList{u"Alpha"_s, u"gamma"_s, u"beta"_s}));
        model.sortBy(ProcessModel::Name);
        QCOMPARE(names(model), (QStringList{u"Alpha"_s, u"beta"_s, u"gamma"_s}));
        model.setOwnOnly(false);
        QCOMPARE(names(model).constLast(), u"rooted"_s);
        model.setSearch(u"ROOT"_s);
        QCOMPARE(names(model), QStringList{u"rooted"_s});
        model.setSearch(u"3"_s);
        QCOMPARE(names(model), QStringList{u"gamma"_s});
    }

    void selectionStaysWithItsProcess()
    {
        ProcessModel model;
        const QAbstractItemModelTester tester(&model);
        model.setProcesses({.processes = {process(1, u"a"_s, 0.5, 1), process(2, u"b"_s, 0.1, 1)}});
        model.select(0);
        QSignalSpy moves(&model, &QAbstractItemModel::rowsMoved);
        model.setProcesses({.processes = {process(1, u"a"_s, 0.2, 1), process(2, u"b"_s, 0.9, 1)}});
        QCOMPARE(moves.count(), 1);
        QCOMPARE(model.selectedRow(), 1);
        QCOMPARE(model.selected().value(u"pid"_s).toInt(), 1);
        // The number belongs to a new process now.
        Process reused = process(1, u"c"_s, 0.2, 1);
        reused.key.startTime = 2;
        model.setProcesses({.processes = {reused, process(2, u"b"_s, 0.9, 1)}});
        QCOMPARE(model.selectedRow(), -1);
        QVERIFY(model.selected().isEmpty());
    }

    void knowsImportantProcesses()
    {
        ProcessModel model;
        model.setProcesses({.processes = {process(getpid() + 1, u"kwin_wayland"_s, 0.5, 1),
                                          process(getpid() + 2, u"nexus-panel"_s, 0.4, 1),
                                          process(getpid() + 3, u"kwin_wayland2"_s, 0.3, 1)}});
        const auto role = [&](int row) {
            model.select(row);
            return model.selected().value(u"role"_s).toInt();
        };
        QCOMPARE(role(0), int(ProcessRole::Session));
        QCOMPARE(role(1), int(ProcessRole::Desktop));
        QCOMPARE(role(2), int(ProcessRole::Program));
        QVERIFY(!model.selected().value(u"itself"_s).toBool());
    }

    void readsThisComputer()
    {
        ProcessModel model;
        model.setActive(true);
        QTRY_VERIFY(model.isReady());
        model.setSearch(QString::number(getpid()));
        QCOMPARE(names(model), QStringList{u"tst_processes"_s});
        model.select(0);
        QVERIFY(model.selected().value(u"itself"_s).toBool());
    }

    void endsChild()
    {
        QProcess child;
        child.start(u"sleep"_s, {u"60"_s});
        QVERIFY(child.waitForStarted());
        const int pid = static_cast<int>(child.processId());
        ProcessControl control;
        QSignalSpy ended(&control, &ProcessControl::ended);

        // A wrong start time stands for a number that was used again.
        control.end(pid, startTime(pid) + 1, false);
        QCOMPARE(ended.count(), 1);
        QVERIFY(!child.waitForFinished(100));

        control.end(pid, startTime(pid), false);
        QTRY_COMPARE(ended.count(), 2);
        QTRY_COMPARE(child.state(), QProcess::NotRunning);
        QCOMPARE(child.exitCode(), SIGTERM);

        // Gone already.
        control.end(pid, 1, false);
        QCOMPARE(ended.count(), 3);
    }

    void forcesStubbornChild()
    {
        QProcess child;
        // The shell ignores SIGTERM and says when it does.
        child.start(u"sh"_s, {u"-c"_s, u"trap '' TERM; echo ready; while :; do sleep 0.1; done"_s});
        QVERIFY(child.waitForReadyRead());
        const int pid = static_cast<int>(child.processId());
        const quint64 start = startTime(pid);
        ProcessControl control;
        control.setPatience(std::chrono::milliseconds(300));
        QSignalSpy ended(&control, &ProcessControl::ended);
        QSignalSpy still(&control, &ProcessControl::stillRunning);
        control.end(pid, start, false);
        QTRY_COMPARE(still.count(), 1);
        QCOMPARE(still.constFirst(), (QVariantList{pid, start, false}));
        QCOMPARE(ended.count(), 0);
        QCOMPARE(child.state(), QProcess::Running);
        control.end(pid, start, true);
        QTRY_COMPARE(ended.count(), 1);
        QTRY_COMPARE(child.exitStatus(), QProcess::CrashExit);
        QCOMPARE(child.exitCode(), SIGKILL);
    }

    void refusesOthers()
    {
        ProcessControl control;
        QSignalSpy failed(&control, &ProcessControl::failed);
        control.end(1, startTime(1), false);
        control.end(getpid(), startTime(getpid()), false);
        control.end(-1, 0, true);
        QCOMPARE(failed.count(), 3);
        QCOMPARE(failed.constFirst().at(1).value<ProcessControl::Error>(), ProcessControl::NotAllowed);

        // A process of another user, which only root can start.
        if (getuid() != 0) {
            QSKIP("Needs root to start a process as another user");
        }
        QProcess child;
        child.start(u"setpriv"_s, {u"--reuid=65534"_s, u"--clear-groups"_s, u"sleep"_s, u"60"_s});
        QVERIFY(child.waitForStarted());
        const int pid = static_cast<int>(child.processId());
        const QString status = u"/proc/%1/status"_s.arg(pid);
        QTRY_COMPARE(procparser::processStatus(readFile(status)).value_or(procparser::ProcessStatus{}).users.value(0),
                     65534U);
        control.end(pid, startTime(pid), true);
        QCOMPARE(failed.count(), 4);
        QVERIFY(!child.waitForFinished(100));
        child.kill();
        QVERIFY(child.waitForFinished());
    }
};

QTEST_GUILESS_MAIN(TestProcesses)
#include "tst_processes.moc"
