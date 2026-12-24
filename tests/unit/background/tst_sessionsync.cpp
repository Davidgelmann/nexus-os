#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

/// Runs the installed program as the systemd units do.
class TestSessionSync : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_work = std::make_unique<QTemporaryDir>();
        QVERIFY(m_work->isValid());
        QVERIFY(QDir(m_work->path()).mkpath("bin"));
        setProgram("printf '[General]\\nColorScheme=%s\\n' \"$1\" >\"$XDG_CONFIG_HOME/kdeglobals\"");
        write("kdeglobals", "[General]\nColorScheme=BreezeDark\n");
        write("kglobalshortcutsrc", "[plasmashell]\nmenu=Meta,Meta,Menu\n");
    }

    // nexus-session-recover.service runs at a Plasma login while this exists.
    void marksASessionUntilEverythingIsBack()
    {
        const QString marker = m_work->filePath("nexus-os/session-active");
        QCOMPARE(run("--enter"), 0);
        QVERIFY(QFile::exists(marker));
        QVERIFY(read("kdeglobals").contains("=Nexus"));
        QVERIFY(!read("kglobalshortcutsrc").contains("plasmashell"));

        setProgram("exit 1");
        QVERIFY(run("--leave") != 0);
        QVERIFY(QFile::exists(marker));

        setProgram("printf '[General]\\nColorScheme=%s\\n' \"$1\" >\"$XDG_CONFIG_HOME/kdeglobals\"");
        QCOMPARE(run("--leave"), 0);
        QVERIFY(!QFile::exists(marker));
        QVERIFY(read("kdeglobals").contains("=BreezeDark"));
        QVERIFY(read("kglobalshortcutsrc").contains("menu=Meta,Meta,Menu"));
        QCOMPARE(run("--leave"), 0);
    }

    void changesNothingWithoutAStateFolder()
    {
        write("nexus-os", "a file in the way");
        QVERIFY(run("--enter") != 0);
        QVERIFY(read("kdeglobals").contains("=BreezeDark"));
        QVERIFY(read("kglobalshortcutsrc").contains("plasmashell"));
    }

private:
    [[nodiscard]] int run(const QString &option) const
    {
        QProcess process;
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(u"PATH"_s, m_work->filePath("bin") + u':' + environment.value(u"PATH"_s));
        environment.insert(u"XDG_STATE_HOME"_s, m_work->path());
        environment.insert(u"XDG_CONFIG_HOME"_s, m_work->path());
        process.setProcessEnvironment(environment);
        process.start(QStringLiteral(SESSION_SYNC), {option});
        return process.waitForFinished() && process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
    }

    /// The stand-in for Plasma's program.
    void setProgram(const QByteArray &code) const
    {
        write("bin/plasma-apply-colorscheme", "#!/bin/sh\n" + code + '\n');
        QVERIFY(QFile::setPermissions(m_work->filePath("bin/plasma-apply-colorscheme"),
                                      QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    }

    void write(const QString &name, const QByteArray &contents) const
    {
        QFile file(m_work->filePath(name));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(contents), contents.size());
    }

    [[nodiscard]] QByteArray read(const QString &name) const
    {
        QFile file(m_work->filePath(name));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    std::unique_ptr<QTemporaryDir> m_work;
};

QTEST_GUILESS_MAIN(TestSessionSync)
#include "tst_sessionsync.moc"
