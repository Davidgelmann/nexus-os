#include "appearancefile.h"
#include "firstrun.h"
#include "livesession.h"
#include "shellsettings.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

#include <array>

using namespace Qt::StringLiterals;

/// The parts of Welcome that work without a window.
class TestWelcomeSetup : public QObject
{
    Q_OBJECT

private:
    static bool write(const QString &path, const QByteArray &content)
    {
        QFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
    }

    static QByteArray read(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

private Q_SLOTS:
    void appearanceIsWrittenAsTheShellReadsIt()
    {
        const QTemporaryDir directory;
        const AppearanceFile file(directory.filePath(u"new/nexus-shell.conf"_s));
        QVERIFY(file.setColorMode(AppearanceFile::ColorMode::Dark));
        QVERIFY(file.setReducedMotion(true));
        QVERIFY(file.setReducedTransparency(true));
        const QByteArray text = read(file.path());
        QVERIFY(text.contains("[appearance]"));
        QVERIFY(text.contains("colorMode=Dark"));
        QVERIFY(text.contains("reducedMotion=true"));
        QVERIFY(text.contains("reducedTransparency=true"));

        const ShellSettings reader(directory.filePath(u"new"_s));
        QCOMPARE(reader.colorMode(), 2);
        QVERIFY(reader.reducedMotion());
        QVERIFY(reader.reducedTransparency());

        QVERIFY(file.setColorMode(AppearanceFile::ColorMode::Light));
        QCOMPARE(ShellSettings(directory.filePath(u"new"_s)).colorMode(), 1);
        QVERIFY(file.setColorMode(AppearanceFile::ColorMode::System));
        QCOMPARE(ShellSettings(directory.filePath(u"new"_s)).colorMode(), 0);
    }

    void appearanceKeepsOtherSettings()
    {
        const QTemporaryDir directory;
        const AppearanceFile file(directory.filePath(u"nexus-shell.conf"_s));
        QVERIFY(write(file.path(), "[window]\nwidth=900\n\n[appearance]\nreducedMotion=true\n"));
        QVERIFY(file.setColorMode(AppearanceFile::ColorMode::Dark));
        const QSettings settings(file.path(), QSettings::IniFormat);
        QCOMPARE(settings.value(u"window/width"_s).toInt(), 900);
        QCOMPARE(settings.value(u"appearance/reducedMotion"_s).toString(), u"true"_s);
    }

    void appearanceReportsAFailure()
    {
        const QTemporaryDir directory;
        QVERIFY(write(directory.filePath(u"file"_s), "x"));
        const AppearanceFile file(directory.filePath(u"file/nexus-shell.conf"_s));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"Cannot save"_s));
        QVERIFY(!file.setReducedMotion(true));
    }

    void firstRunDecision_data()
    {
        QTest::addColumn<QByteArray>("content");
        QTest::addColumn<bool>("opens");
        QTest::newRow("new user") << QByteArray() << true;
        QTest::newRow("finished") << QByteArray("finished=true\n") << false;
        QTest::newRow("switched off before finishing") << QByteArray("showAtLogin=false\n") << false;
        QTest::newRow("switched on after finishing") << QByteArray("finished=true\nshowAtLogin=true\n") << true;
        QTest::newRow("switched off after finishing") << QByteArray("finished=true\nshowAtLogin=false\n") << false;
        QTest::newRow("unknown text") << QByteArray("finished=true\nshowAtLogin=perhaps\n") << false;
    }

    void firstRunDecision()
    {
        QFETCH(const QByteArray, content);
        QFETCH(const bool, opens);
        const QTemporaryDir directory;
        const QString path = directory.filePath(u"NexusWelcome.conf"_s);
        if (!content.isEmpty()) {
            QVERIFY(write(path, "[General]\n" + content));
        }
        QCOMPARE(FirstRun(path).shouldOpen(), opens);
    }

    void firstRunRemembersChoices()
    {
        const QTemporaryDir directory;
        const FirstRun firstRun(directory.filePath(u"NexusWelcome.conf"_s));
        QVERIFY(firstRun.shouldOpen());
        QVERIFY(!firstRun.showAtLogin());
        QVERIFY(firstRun.setFinished());
        QVERIFY(!firstRun.shouldOpen());
        QVERIFY(firstRun.setShowAtLogin(true));
        QVERIFY(firstRun.showAtLogin());
        QVERIFY(firstRun.shouldOpen());
        QVERIFY(firstRun.setShowAtLogin(false));
        QVERIFY(!firstRun.shouldOpen());
    }

    void firstRunOptionIsRemoved()
    {
        QByteArray program("--first-run");
        QByteArray option("--first-run");
        QByteArray other("--page");
        QByteArray value("look");
        std::array<char *, 6> arguments{program.data(), option.data(), other.data(),
                                        value.data(),   option.data(), nullptr};
        int count = 5;
        QVERIFY(FirstRun::takeOption(count, arguments.data()));
        QCOMPARE(count, 3);
        QCOMPARE(arguments[0], program.data());
        QCOMPARE(arguments[1], other.data());
        QCOMPARE(arguments[2], value.data());
        QCOMPARE(arguments[3], nullptr);
        QVERIFY(!FirstRun::takeOption(count, arguments.data()));
        QCOMPARE(count, 3);
    }

    void programQuitsAtLoginOnceFinished()
    {
        const QTemporaryDir home;
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(u"HOME"_s, home.path());
        environment.insert(u"XDG_CONFIG_HOME"_s, home.path());
        const auto output = [&environment] {
            QProcess program;
            program.setProcessEnvironment(environment);
            program.start(QStringLiteral(WELCOME_PROGRAM), {u"--first-run"_s, u"--check-startup"_s});
            const bool ended = program.waitForFinished(20000);
            return ended && program.exitStatus() == QProcess::NormalExit && program.exitCode() == 0
                       ? program.readAllStandardOutput()
                       : QByteArray("failed: ") + program.readAllStandardError();
        };
        QVERIFY2(output().contains("first frame shown"), "The window has to open for a new user");
        QDir().mkpath(home.filePath(u"nexus-os"_s));
        QVERIFY(write(home.filePath(u"nexus-os/NexusWelcome.conf"_s), "[General]\nfinished=true\n"));
        QCOMPARE(output(), QByteArray());
        QVERIFY(write(home.filePath(u"nexus-os/NexusWelcome.conf"_s), "[General]\nshowAtLogin=false\n"));
        QCOMPARE(output(), QByteArray());
    }

    void liveSessionIsDetected()
    {
        const QTemporaryDir directory;
        const QString folder = directory.filePath(u"casper"_s);
        const QString commandLine = directory.filePath(u"cmdline"_s);
        QVERIFY(!isLiveSession(folder, commandLine));

        QVERIFY(write(commandLine, "BOOT_IMAGE=/vmlinuz root=UUID=1 quiet notboot=casper boot=casperish\n"));
        QVERIFY(!isLiveSession(folder, commandLine));
        QVERIFY(write(commandLine, "BOOT_IMAGE=/casper/vmlinuz boot=casper quiet splash\n"));
        QVERIFY(isLiveSession(folder, commandLine));
        QVERIFY(write(commandLine, "quiet boot=casper\n"));
        QVERIFY(isLiveSession(folder, commandLine));

        QVERIFY(write(commandLine, "quiet\n"));
        QVERIFY(write(folder, "a file, not a folder"));
        QVERIFY(!isLiveSession(folder, commandLine));
        QVERIFY(QFile::remove(folder) && QDir().mkpath(folder));
        QVERIFY(isLiveSession(folder, commandLine));
    }
};

QTEST_GUILESS_MAIN(TestWelcomeSetup)
#include "tst_welcomesetup.moc"
