#include "systemreaders.h"

#include <QTemporaryDir>
#include <QTest>

class TestSystemReaders : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void parsesQuotedAndPlainValues()
    {
        const auto result = nexus::parseOsRelease("NAME=\"NEXUS OS\"\nID=nexus\nVERSION_ID='1.0'\n");
        QCOMPARE(result.value("NAME"), "NEXUS OS");
        QCOMPARE(result.value("ID"), "nexus");
        QCOMPARE(result.value("VERSION_ID"), "1.0");
    }

    void unescapesDoubleQuotedValues()
    {
        const auto result = nexus::parseOsRelease("PRETTY_NAME=\"A \\\"quoted\\\" \\$name\"");
        QCOMPARE(result.value("PRETTY_NAME"), "A \"quoted\" $name");
    }

    void skipsMalformedLines()
    {
        const auto result =
            nexus::parseOsRelease("# comment\n\nnovalue\n=x\nlower=1\n1A=2\nOPEN=\"abc\nTAIL=\"abc\\\"\nID=ok");
        QCOMPARE(result.size(), 1);
        QCOMPARE(result.value("ID"), "ok");
    }

    void readsMemoryTotal()
    {
        QCOMPARE(nexus::parseMemTotalBytes("MemTotal:       16384 kB\nMemFree: 1 kB\n"), 16384LL * 1024);
    }

    void rejectsBadMemoryData_data()
    {
        QTest::addColumn<QByteArray>("contents");
        QTest::newRow("empty") << QByteArray();
        QTest::newRow("missing") << QByteArray("MemFree: 1 kB\n");
        QTest::newRow("not a number") << QByteArray("MemTotal: lots kB\n");
        QTest::newRow("negative") << QByteArray("MemTotal: -5 kB\n");
        QTest::newRow("wrong unit") << QByteArray("MemTotal: 5 MB\n");
        QTest::newRow("overflow") << QByteArray("MemTotal: 9223372036854775807 kB\n");
    }

    void rejectsBadMemoryData()
    {
        QFETCH(QByteArray, contents);
        QVERIFY(!nexus::parseMemTotalBytes(contents).has_value());
    }

    void reportsUnreadableFile()
    {
        const QTemporaryDir directory;
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Cannot read"));
        QVERIFY(!nexus::readSystemFile(directory.filePath("missing")).has_value());
    }
};

QTEST_GUILESS_MAIN(TestSystemReaders)
#include "tst_systemreaders.moc"
