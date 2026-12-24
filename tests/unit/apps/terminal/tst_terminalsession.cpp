#include "terminalsession.h"
#include "terminaltext.h"

#include "apptest.h"

#include <QElapsedTimer>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryFile>
#include <QTimer>

#include <csignal>

#include <fcntl.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace
{

QString allText(TerminalSession &session)
{
    const TerminalScreen &screen = session.screen();
    return terminal::textOf(screen, {{screen.firstLine(), 0}, {screen.endLine(), 0}});
}

qint64 residentMegabytes()
{
    QFile file(u"/proc/self/statm"_s);
    return file.open(QIODevice::ReadOnly) ? file.readAll().split(' ').value(1).toLongLong() * 4096 / 1000000 : 0;
}

} // namespace

/// Real programs in a real pseudo terminal.
class TestTerminalSession : public QObject
{
    Q_OBJECT

private:
    const apptest::TemporaryHome m_home;

    static void run(TerminalSession &session, const QString &script)
    {
        session.setProperty("command", QStringList{u"/bin/sh"_s, u"-c"_s, script});
        session.start();
    }

private Q_SLOTS:
    void init() { qputenv("SHELL", "/bin/sh"); }

    void shell()
    {
        TerminalSession session;
        session.resize(30, 100);
        session.start();
        QVERIFY(session.running());
        QCOMPARE(session.title(), "sh");
        QCOMPARE(session.workingDirectory(), QDir::homePath());
        session.screen().sendText(u"stty size; echo $TERM $COLORTERM; tty; cd /usr\r"_s);
        QTRY_VERIFY(allText(session).contains("30 100\nxterm-256color truecolor\n/dev/pts/"));
        QTRY_COMPARE(session.workingDirectory(), "/usr");
        session.resize(20, 70);
        session.screen().sendText(u"clear; stty size\r"_s);
        QTRY_VERIFY(allText(session).contains("20 70"));
        QCOMPARE(session.busyProgram(), QString());

        const QSignalSpy completed(&session, &TerminalSession::completed);
        session.screen().sendText(u"exit\r"_s);
        QTRY_COMPARE(completed.size(), 1);
        QVERIFY(!session.running());
        QVERIFY(session.failure().isEmpty());
    }

    void busyProgram()
    {
        TerminalSession session;
        session.start();
        session.screen().sendText(u"sleep 100\r"_s);
        QTRY_COMPARE(session.busyProgram(), "sleep");
        session.screen().sendKey(Qt::Key_C, Qt::ControlModifier, u"\x03"_s);
        QTRY_COMPARE(session.busyProgram(), QString());
    }

    void exitStatus()
    {
        TerminalSession session;
        const QSignalSpy completed(&session, &TerminalSession::completed);
        run(session, u"echo last words; exit 7"_s);
        QTRY_VERIFY(!session.running());
        QCOMPARE(session.exitCode(), 7);
        QCOMPARE(session.failure(), "sh ended with exit code 7.");
        QVERIFY(allText(session).contains("last words"));
        // The same tab can be used again.
        run(session, u"kill -9 $$"_s);
        QVERIFY(session.failure().isEmpty());
        QTRY_VERIFY(!session.running());
        QCOMPARE(session.failure(), "sh was ended by signal 9 (Killed).");
        QCOMPARE(completed.size(), 0);
    }

    // A shell ends with the code of the last command. That is no failure if the
    // user left it, but it is one if the shell did not even start properly.
    void shellExitStatus()
    {
        TerminalSession session;
        const QSignalSpy completed(&session, &TerminalSession::completed);
        session.start();
        session.screen().sendText(u"exit 3\r"_s);
        QTRY_COMPARE(completed.size(), 1);
        QVERIFY(session.failure().isEmpty());

        QFile broken(m_home.path() + u"/broken-shell"_s);
        QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("#!/bin/sh\nprintf '\\033[c'\nexit 3\n");
        broken.close();
        QVERIFY(broken.setPermissions(QFile::ReadOwner | QFile::ExeOwner));
        qputenv("SHELL", broken.fileName().toLocal8Bit());
        session.start();
        QTRY_VERIFY(!session.running());
        QCOMPARE(session.failure(), "broken-shell ended with exit code 3.");
        QCOMPARE(completed.size(), 1);
    }

    void cannotStart()
    {
        TerminalSession session;
        session.setProperty("command", QStringList{u"no-such-program"_s});
        session.start();
        QCOMPARE(session.failure(), u"There is no program named “no-such-program”."_s);
        QVERIFY(!session.running());
        session.setProperty("command", QStringList{u"/etc/passwd"_s});
        session.start();
        QVERIFY(session.failure().contains("Permission denied"));
        session.setProperty("command", QStringList());
        session.setProperty("directory", u"/no/such/folder"_s);
        session.start();
        QVERIFY(session.failure().contains("No such file"));
    }

    // Output that is still on its way when the program ends is not lost, and a
    // program that stays in the background does not keep the tab open.
    void lastOutput()
    {
        TerminalSession session;
        session.setScrollbackLines(100000);
        run(session, u"i=0; while [ $i -lt 20000 ]; do echo line $i; i=$((i+1)); done"_s);
        QTRY_VERIFY_WITH_TIMEOUT(!session.running(), 20000);
        QVERIFY(allText(session).contains("line 19999"));

        TerminalSession background;
        run(background, u"sleep 30 & echo done"_s);
        QTRY_VERIFY_WITH_TIMEOUT(!background.running(), 3000);
        QVERIFY(allText(background).contains("done"));
    }

    void closingEndsPrograms()
    {
        pid_t pid = 0;
        {
            TerminalSession session;
            run(session, u"echo pid $$; exec sleep 100"_s);
            QTRY_VERIFY(allText(session).contains(QRegularExpression("pid \\d+")));
            pid = pid_t(allText(session).section(u' ', 1).section(u'\n', 0, 0).toInt());
            QVERIFY(pid > 1);
            QCOMPARE(kill(pid, 0), 0);
        }
        // Gone also means that no zombie is left.
        QTRY_VERIFY(kill(pid, 0) != 0);
    }

    void openFilesAreNotInherited()
    {
        // As a library without care would open it.
        const int careless = open("/dev/null", O_RDONLY); // NOLINT(android-cloexec-open)
        QVERIFY(careless > 2);
        const auto closeIt = qScopeGuard([careless] { close(careless); });
        TerminalSession session;
        run(session, u"ls /proc/self/fd | tr '\\n' ' '"_s);
        QTRY_VERIFY(!session.running());
        // 3 is the folder that ls reads.
        QCOMPARE(allText(session).trimmed(), "0 1 2 3");
    }

    void largeInput()
    {
        TerminalSession session;
        run(session, u"stty raw -echo; echo ready; head -c 3000000 | wc -c"_s);
        QTRY_VERIFY(allText(session).contains("ready"));
        session.screen().sendPaste(QString(3000000, u'x'));
        QTRY_VERIFY_WITH_TIMEOUT(allText(session).contains("3000000"), 20000);
    }

    void throughput()
    {
        QTemporaryFile file;
        QVERIFY(file.open());
        QByteArray line;
        for (int i = 0; i < 8; ++i) {
            line += "\x1b[3" + QByteArray::number(i) + "mtext " + QByteArray::number(i) + " ";
        }
        line += "\x1b[0m\n";
        constexpr int Megabytes = 10;
        while (file.size() < qint64{Megabytes} * 1000000) {
            file.write(line.repeated(1000));
        }
        file.flush();

        TerminalSession session;
        session.resize(40, 120);
        const qint64 before = residentMegabytes();
        // The event loop has to turn often enough for a smooth window.
        qint64 longest = 0;
        QElapsedTimer sinceTick;
        sinceTick.start();
        QTimer ticks;
        connect(&ticks, &QTimer::timeout, this, [&] { longest = std::max(longest, sinceTick.restart()); });
        ticks.start(1);
        QElapsedTimer elapsed;
        elapsed.start();
        session.setProperty("command", QStringList{u"cat"_s, file.fileName()});
        session.start();
        QTRY_VERIFY_WITH_TIMEOUT(!session.running(), 120000);
        const qint64 grown = residentMegabytes() - before;
        qInfo("%d MB in %lld ms, longest pause %lld ms, memory grew by %lld MB", Megabytes, elapsed.elapsed(), longest,
              grown);
        QVERIFY(session.failure().isEmpty());
        QCOMPARE(session.screen().screenTop() - session.screen().firstLine(), 10000);
        QVERIFY(elapsed.elapsed() < 60000);
        QVERIFY(longest < 200);
        QVERIFY(grown < 100);
    }

    // Few bytes that make much work must not stop the window either.
    void hostileOutput_data()
    {
        QTest::addColumn<QByteArray>("piece");
        QTest::addColumn<int>("count");
        QTest::newRow("scroll") << QByteArray("\x1b[99999S") << 20000;
        QTest::newRow("fill") << QByteArray("\x1b#8") << 20000;
        QTest::newRow("clear") << QByteArray("\x1b[2J") << 20000;
        QTest::newRow("insert") << QByteArray("\x1b[H\x1b[99999L") << 20000;
        QTest::newRow("marks") << QByteArray("\xcc\x81") << 1000000;
        QTest::newRow("questions") << QByteArray("\x1b[c") << 300000;
        QTest::newRow("titles") << QByteArray("\x1b]2;a\x07\x1b]2;b\x07\x07") << 50000;
    }

    void hostileOutput()
    {
        QFETCH(QByteArray, piece);
        QFETCH(int, count);
        QTemporaryFile file;
        QVERIFY(file.open());
        file.write(piece.repeated(count));
        file.flush();
        TerminalSession session;
        session.resize(60, 200);
        const qint64 before = residentMegabytes();
        qint64 longest = 0;
        QElapsedTimer sinceTick;
        sinceTick.start();
        QTimer ticks;
        connect(&ticks, &QTimer::timeout, this, [&] { longest = std::max(longest, sinceTick.restart()); });
        ticks.start(1);
        QElapsedTimer elapsed;
        elapsed.start();
        session.setProperty("command", QStringList{u"cat"_s, file.fileName()});
        session.start();
        QTRY_VERIFY_WITH_TIMEOUT(!session.running(), 60000);
        const qint64 grown = residentMegabytes() - before;
        qInfo("%lld ms, longest pause %lld ms, memory grew by %lld MB", elapsed.elapsed(), longest, grown);
        QVERIFY(session.failure().isEmpty());
        QVERIFY(longest < 1000);
        QVERIFY(grown < 100);
    }

    // The interrupt arrives although output never ends.
    void endlessOutput()
    {
        TerminalSession session;
        session.start();
        session.screen().sendText(u"yes\r"_s);
        QTRY_VERIFY(session.screen().screenTop() > 5000);
        session.screen().sendKey(Qt::Key_C, Qt::ControlModifier, u"\x03"_s);
        QTRY_COMPARE(session.busyProgram(), QString());
    }
};

QTEST_MAIN(TestTerminalSession)
#include "tst_terminalsession.moc"
