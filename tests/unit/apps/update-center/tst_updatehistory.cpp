#include "aptlog.h"
#include "historymodel.h"

#include <KCompressionDevice>

#include <QAbstractItemModelTester>
#include <QBuffer>
#include <QDir>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

namespace
{

constexpr auto Current = R"(
Start-Date: 2026-12-22  09:15:02
Commandline: packagekit role='update-packages'
Requested-By: anna (1000)
Upgrade: openssl:amd64 (3.5.0-1, 3.5.0-2), libssl3t64:amd64 (3.5.0-1, 3.5.0-2)
Install: linux-image-7.0.0-12-generic:amd64 (7.0.0-12.12, automatic)
End-Date: 2026-12-22  09:16:40

Start-Date: 2026-12-23  08:00:00
Commandline: apt remove nano
Remove: nano:amd64 (8.4-1)
Purge: joe:amd64 (4.6-1)
Error: Sub-process /usr/bin/dpkg returned an error code (1)
End-Date: 2026-12-23  08:00:03
)";

constexpr auto Rotated = R"(
Start-Date: 2026-11-02  06:12:44
Commandline: /usr/bin/unattended-upgrade
Upgrade: curl:amd64 (8.1, 8.2)
End-Date: 2026-11-02  06:12:50
)";

QList<HistoryEntry> parse(const QByteArray &text)
{
    QList<HistoryEntry> entries;
    AptLogParser parser([&](HistoryEntry entry) { entries.append(std::move(entry)); });
    QBuffer buffer;
    buffer.setData(text);
    buffer.open(QIODevice::ReadOnly);
    parser.read(buffer);
    return entries;
}

void write(const QString &path, const QByteArray &data)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
}

void writeCompressed(const QString &path, const QByteArray &data)
{
    KCompressionDevice file(path, KCompressionDevice::GZip);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
}

} // namespace

/// Reads APT logs in all shapes.
class TestUpdateHistory : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void parsesRuns()
    {
        const QList<HistoryEntry> entries = parse(Current);
        QCOMPARE(entries.size(), 2);
        const HistoryEntry &first = entries.at(0);
        QCOMPARE(first.start, QDateTime(QDate(2026, 12, 22), QTime(9, 15, 2)));
        QCOMPARE(first.command, u"packagekit role='update-packages'"_s);
        QVERIFY(first.completed);
        QCOMPARE(first.changes.size(), 3);
        QCOMPARE(first.changes.at(0),
                 (PackageChange{PackageChange::Updated, u"openssl"_s, u"3.5.0-1"_s, u"3.5.0-2"_s}));
        QCOMPARE(first.changes.at(2), (PackageChange{PackageChange::Installed, u"linux-image-7.0.0-12-generic"_s,
                                                     QString(), u"7.0.0-12.12"_s}));
        const HistoryEntry &second = entries.at(1);
        QCOMPARE(second.changes.at(0), (PackageChange{PackageChange::Removed, u"nano"_s, u"8.4-1"_s, QString()}));
        QCOMPARE(second.changes.size(), 2);
        QVERIFY(second.error.contains(u"error code"_s));
    }

    void toleratesOddInput()
    {
        // Cut off in the middle, without dates, without versions, wrong bytes.
        QCOMPARE(parse("Install: a:amd64 (1)\nEnd-Date: x\n").size(), 0);
        QCOMPARE(parse("").size(), 0);
        QCOMPARE(parse(QByteArray("\x00\xff\xfe\n\n:\n: \n", 9)).size(), 0);
        QCOMPARE(parse("Start-Date: 2026-12-22  09:15:02\nCommandline: apt update\n").size(), 0);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"without a valid date"_s));
        QCOMPARE(parse("Start-Date: yesterday\nInstall: a:amd64 (1)\n").size(), 0);

        const QList<HistoryEntry> cut =
            parse("Start-Date: 2026-12-22  09:15:02\nWhat: ever\nUpgrade: a:amd64 (1, 2), b:a");
        QCOMPARE(cut.size(), 1);
        QVERIFY(!cut.constFirst().completed);
        QCOMPARE(cut.constFirst().changes.size(), 2);

        // No empty line between two runs.
        QCOMPARE(parse("Start-Date: 2026-12-22  09:15:02\nInstall: a (1)\nStart-Date: 2026-12-22  09:16:02\n"
                       "Install: b (1)\n")
                     .size(),
                 2);

        const auto names = [](const QString &text) {
            QStringList result;
            for (const PackageChange &change : AptLogParser::parsePackages(PackageChange::Updated, text)) {
                result.append(change.name + u'|' + change.oldVersion + u'|' + change.newVersion);
            }
            return result;
        };
        QCOMPARE(names(u"a, b:amd64 (, ), c (1"_s), (QStringList{u"a||"_s, u"b||"_s, u"c||1"_s}));
        QCOMPARE(names(u", ,()"_s), QStringList());
    }

    void readsRotatedFiles()
    {
        const QTemporaryDir directory;
        write(directory.filePath(u"history.log"_s), Current);
        writeCompressed(directory.filePath(u"history.log.1.gz"_s), Rotated);
        write(directory.filePath(u"history.log.2.gz"_s), "this is not compressed");
        write(directory.filePath(u"term.log"_s), Rotated);
        QVERIFY(QDir(directory.path()).mkdir(u"history.log.d"_s));

        const HistoryResult result = readAptHistory(directory.path());
        QCOMPARE(result.entries.size(), 3);
        QCOMPARE(result.entries.at(0).start.date(), QDate(2026, 12, 23));
        QCOMPARE(result.entries.at(2).command, u"/usr/bin/unattended-upgrade"_s);
        QVERIFY(result.folderExists);
        QVERIFY(!readAptHistory(directory.filePath(u"missing"_s)).folderExists);
        QVERIFY(readAptHistory(directory.path(), [] { return true; }).entries.isEmpty());
    }

    void damagedArchiveKeepsWhatItCanRead()
    {
        const QTemporaryDir directory;
        QByteArray text;
        for (int i = 0; i < 2000; ++i) {
            text += "Start-Date: 2026-11-02  06:12:44\nInstall: package" + QByteArray::number(i * 7919) +
                    ":amd64 (1)\nEnd-Date: 2026-11-02  06:12:50\n\n";
        }
        const QString path = directory.filePath(u"history.log.1.gz"_s);
        writeCompressed(path, text);
        QFile file(path);
        QVERIFY(file.resize(file.size() / 2));
        const qsizetype count = readAptHistory(directory.path()).entries.size();
        QVERIFY2(count > 0 && count < 2000, qPrintable(QString::number(count)));
    }

    void modelFilters()
    {
        const QTemporaryDir directory;
        write(directory.filePath(u"history.log"_s), Current);
        HistoryModel model;
        const QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.setDirectory(directory.path());
        QVERIFY(model.loading());
        QTRY_COMPARE(model.count(), 2);
        QVERIFY(!model.loading());
        QCOMPARE(model.data(model.index(0), HistoryModel::DayRole), u"2026-12-23"_s);
        QCOMPARE(model.data(model.index(1), HistoryModel::CountsRole).toMap().value(u"updated"_s), 2);

        model.setFilter(u" SSL "_s);
        QCOMPARE(model.count(), 1);
        QCOMPARE(model.total(), 2);
        QCOMPARE(model.data(model.index(0), HistoryModel::ChangesRole).toList().size(), 2);
        model.setFilter(u"nothing"_s);
        QCOMPARE(model.count(), 0);
        model.setFilter({});
        writeCompressed(directory.filePath(u"history.log.1.gz"_s), Rotated);
        model.reload();
        QTRY_COMPARE(model.count(), 3);
    }
};

QTEST_GUILESS_MAIN(TestUpdateHistory)
#include "tst_updatehistory.moc"
