#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

/// Runs the real program and checks its exit code, also when startup fails.
/// Failures come from a stand-in for QtQuick.Templates on QML_IMPORT_PATH, which
/// Qt searches before the installed module.
class TestStartup : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void showsFirstFrame()
    {
        const QTemporaryDir work;
        const Result result = run(QStringLiteral(NEXUS_SHELL), {"--check-startup"}, work.path());
        QVERIFY2(result.exitCode == 0, result.output);
        QVERIFY(result.output.contains("first frame shown on platform offscreen"));
    }

    void installedProgramStarts()
    {
        const QTemporaryDir work;
        const Result install = run(QStringLiteral(CMAKE_PROGRAM),
                                   {"--install", QStringLiteral(BUILD_DIR), "--prefix", work.path()}, work.path());
        QVERIFY2(install.exitCode == 0, install.output);
        QVERIFY(QFile::exists(work.filePath("share/applications/io.github.davidgelmann.NexusShell.desktop")));
        const Result result = run(work.filePath("bin/nexus-shell"), {"--check-startup"}, work.path());
        QVERIFY2(result.exitCode == 0, result.output);
    }

    void failsWithoutFrame_data()
    {
        QTest::addColumn<bool>("checkStartup");
        QTest::addColumn<QByteArray>("onCompleted");
        QTest::addColumn<QByteArray>("message");
        QTest::newRow("broken interface") << false << QByteArray("{") << QByteArray("failed to load component");
        QTest::newRow("broken interface, checked") << true << QByteArray("{") << QByteArray("failed to load component");
        QTest::newRow("window never shown")
            << true << QByteArray("Window.window.visible = false") << QByteArray("no frame was shown");
        QTest::newRow("quits before the first frame")
            << true << QByteArray("{ Window.window.visible = false; Qt.callLater(Qt.quit) }")
            << QByteArray("no frame was shown");
    }

    void failsWithoutFrame()
    {
        QFETCH(bool, checkStartup);
        QFETCH(QByteArray, onCompleted);
        QFETCH(QByteArray, message);
        const QTemporaryDir work;
        const QString module = work.filePath("QtQuick/Templates/");
        QVERIFY(QDir().mkpath(module));
        QVERIFY(write(module + "qmldir", "module QtQuick.Templates\nAbstractButton 6.0 AbstractButton.qml\n"
                                         "Switch 6.0 AbstractButton.qml\nControl 6.0 AbstractButton.qml\n"));
        QVERIFY(write(module + "AbstractButton.qml",
                      "import QtQuick\nItem {\n"
                      "property bool visualFocus; property bool hovered; property bool checked\n"
                      "property string text; property font font; property int focusPolicy\n"
                      "property Item background; property Item contentItem; property Item indicator\n"
                      "signal clicked; signal toggled; function click() {}\n"
                      "Component.onCompleted: " +
                          onCompleted + "\n}\n"));

        const QStringList arguments = checkStartup ? QStringList{"--check-startup"} : QStringList{};
        const Result result = run(QStringLiteral(NEXUS_SHELL), arguments, work.path());
        QVERIFY2(result.exitCode > 0, result.output);
        QVERIFY2(result.output.contains(message), result.output);
        QVERIFY(!result.output.contains("first frame shown"));
    }

private:
    struct Result {
        int exitCode = -1; ///< Negative when the program crashed or hung.
        QByteArray output;
    };

    static bool write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
    }

    static Result run(const QString &program, const QStringList &arguments, const QString &workPath)
    {
        QProcess process;
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert("XDG_CONFIG_HOME", workPath);
        environment.insert("QML_IMPORT_PATH", workPath);
        process.setProcessEnvironment(environment);
        process.setWorkingDirectory(workPath);
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.start(program, arguments);
        if (!process.waitForFinished(20000)) {
            process.kill();
            process.waitForFinished();
            return {-1, "did not finish: " + process.readAll()};
        }
        const bool exited = process.exitStatus() == QProcess::NormalExit;
        return {exited ? process.exitCode() : -1, process.readAll()};
    }
};

QTEST_GUILESS_MAIN(TestStartup)
#include "tst_startup.moc"
