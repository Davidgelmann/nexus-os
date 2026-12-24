#include "themesync.h"

#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

/// Runs a stand-in for plasma-apply-colorscheme that writes the scheme into
/// kdeglobals and records how it was called.
class TestThemeSync : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_work = std::make_unique<QTemporaryDir>();
        QVERIFY(m_work->isValid());
        QVERIFY(qputenv("XDG_CONFIG_HOME", m_work->path().toLocal8Bit()));
        QVERIFY(qputenv("XDG_CONFIG_DIRS", m_work->filePath("none").toLocal8Bit()));
        QVERIFY(write("apply", "#!/bin/sh\necho \"$# $1 $QT_QPA_PLATFORM\" >>\"" + m_work->path().toLocal8Bit() +
                                   "/calls\"\nprintf '[General]\\nColorScheme=%s\\n' \"$1\" >\"$XDG_CONFIG_HOME/"
                                   "kdeglobals\"\n"));
        QVERIFY(
            QFile::setPermissions(m_work->filePath("apply"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    }

    void followsColorMode()
    {
        ThemeSync sync = create();
        QVERIFY(sync.apply(2));
        QVERIFY(sync.apply(2)); // Already right, so nothing runs.
        QVERIFY(sync.apply(1));
        QCOMPARE(calls(), QByteArrayList({"1 NexusDark offscreen", "1 NexusLight offscreen"}));
    }

    void systemKeepsBrightness_data()
    {
        QTest::addColumn<QByteArray>("globals");
        QTest::addColumn<QByteArrayList>("expected");
        const QByteArray window = "\n[Colors:Window]\nBackgroundNormal=";
        QTest::newRow("no file") << QByteArray() << QByteArrayList{"1 NexusLight offscreen"};
        QTest::newRow("light") << "[General]\nColorScheme=Snow" + window + "239,240,241"
                               << QByteArrayList{"1 NexusLight offscreen"};
        QTest::newRow("dark") << "[General]\nColorScheme=Night" + window + "32,35,38"
                              << QByteArrayList{"1 NexusDark offscreen"};
        QTest::newRow("dark hex") << "[General]\nColorScheme=Night" + window + "#202326"
                                  << QByteArrayList{"1 NexusDark offscreen"};
        QTest::newRow("broken colour") << "[General]\nColorScheme=Night" + window + "?"
                                       << QByteArrayList{"1 NexusLight offscreen"};
        QTest::newRow("NEXUS already") << QByteArray("[General]\nColorScheme=NexusDark\n") << QByteArrayList{};
    }

    void systemKeepsBrightness()
    {
        QFETCH(QByteArray, globals);
        QFETCH(QByteArrayList, expected);
        QVERIFY(write("kdeglobals", globals));
        ThemeSync sync = create();
        QVERIFY(sync.apply(0));
        QCOMPARE(calls(), expected);
    }

    void restoresUserScheme()
    {
        QVERIFY(write("kdeglobals", "[General]\nColorScheme=BreezeDark\n"));
        QVERIFY(create().apply(1));
        // As after a crash: a new process finds a NEXUS scheme in use.
        QVERIFY(create().apply(2));
        QVERIFY(create().restore());
        QVERIFY(create().restore()); // Only once.
        QCOMPARE(calls(),
                 QByteArrayList({"1 NexusLight offscreen", "1 NexusDark offscreen", "1 BreezeDark offscreen"}));
    }

    void restoreCanBeRepeatedAfterAFailure()
    {
        QVERIFY(write("kdeglobals", "[General]\nColorScheme=BreezeDark\n"));
        QVERIFY(create().apply(1));
        QVERIFY(QFile::rename(m_work->filePath("apply"), m_work->filePath("kept")));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Could not apply"));
        QVERIFY(!create().restore());
        QVERIFY(QFile::rename(m_work->filePath("kept"), m_work->filePath("apply")));
        QVERIFY(create().restore());
        QCOMPARE(calls().last(), "1 BreezeDark offscreen");
    }

    void changesNothingThatItCannotGiveBack()
    {
        QVERIFY(write("kdeglobals", "[General]\nColorScheme=BreezeDark\n"));
        QVERIFY(write("file", ""));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Cannot save the colour scheme"));
        QVERIFY(!ThemeSync(m_work->filePath("apply"), m_work->filePath("file/state")).apply(1));
        QCOMPARE(calls(), QByteArrayList());
    }

    void restoreKeepsLaterChoice()
    {
        QVERIFY(create().apply(1));
        QVERIFY(write("kdeglobals", "[General]\nColorScheme=Mine\n"));
        QVERIFY(create().restore());
        QCOMPARE(calls(), QByteArrayList{"1 NexusLight offscreen"});
    }

    void restoreRejectsOptions()
    {
        QVERIFY(write("kdeglobals", "[General]\nColorScheme=--accent-color\n"));
        QVERIFY(create().apply(1));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Ignoring the stored colour scheme"));
        QVERIFY(!create().restore());
        QCOMPARE(calls(), QByteArrayList{"1 NexusLight offscreen"});
    }

    void reportsMissingProgram()
    {
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("is not installed"));
        QVERIFY(!ThemeSync({}, m_work->filePath("state")).apply(2));
    }

    void reportsFailure()
    {
        QVERIFY(write("apply", "#!/bin/sh\nexit 3\n"));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Could not apply"));
        QVERIFY(!create().apply(2));
    }

private:
    [[nodiscard]] ThemeSync create() const { return {m_work->filePath("apply"), m_work->filePath("state")}; }

    [[nodiscard]] bool write(const QString &name, const QByteArray &contents) const
    {
        QFile file(m_work->filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
    }

    [[nodiscard]] QByteArrayList calls() const
    {
        QFile file(m_work->filePath("calls"));
        if (!file.open(QIODevice::ReadOnly)) {
            return {};
        }
        return file.readAll().trimmed().split('\n');
    }

    std::unique_ptr<QTemporaryDir> m_work;
};

QTEST_GUILESS_MAIN(TestThemeSync)
#include "tst_themesync.moc"
