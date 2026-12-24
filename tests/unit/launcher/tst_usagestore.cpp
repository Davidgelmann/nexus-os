#include "usagestore.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

class TestUsageStore : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_directory = std::make_unique<QTemporaryDir>();
        QVERIFY(m_directory->isValid());
        m_path = m_directory->filePath("state/usage.json");
    }

    void usesTheStateFolder()
    {
        qputenv("XDG_STATE_HOME", m_directory->path().toLocal8Bit());
        QCOMPARE(UsageStore::defaultPath(), m_directory->filePath("nexus-os/launcher-usage.json"));
    }

    void remembersInAPrivateFile()
    {
        const QDateTime now = QDateTime::currentDateTimeUtc();
        {
            UsageStore store(m_path);
            store.record("foot", now);
            store.record("foot", now);
            store.record("kate", now);
        }
        QCOMPARE(QFile::permissions(m_path) & ~(QFile::ReadUser | QFile::WriteUser),
                 QFile::ReadOwner | QFile::WriteOwner);
        const UsageStore store(m_path);
        QVERIFY(store.score("foot", now) > 1.9);
        QVERIFY(store.score("foot", now) > store.score("kate", now));
        QCOMPARE(store.score("other", now), 0.0);
    }

    void recentUseCountsMore()
    {
        const QDateTime now = QDateTime::currentDateTimeUtc();
        UsageStore store(m_path);
        store.record("old", now.addDays(-60));
        store.record("old", now.addDays(-60));
        store.record("new", now);
        QVERIFY(store.score("new", now) > store.score("old", now));
        QVERIFY(store.score("old", now) > 0);
        // A clock that was set back must not raise a score.
        QVERIFY(store.score("new", now.addDays(-300)) <= 1);
    }

    void clearRemovesTheFile()
    {
        UsageStore store(m_path);
        store.record("foot");
        QVERIFY(QFile::exists(m_path));
        store.clear();
        QVERIFY(!QFile::exists(m_path));
        QVERIFY(store.isEmpty());
    }

    void keepsALimitedNumber()
    {
        const QDateTime now = QDateTime::currentDateTimeUtc();
        UsageStore store(m_path);
        for (int i = 0; i < 230; ++i) {
            store.record(QString::number(i), now.addSecs(i));
        }
        QCOMPARE(store.score("0", now), 0.0);
        QVERIFY(store.score("229", now) > 0);
    }

    void ignoresBrokenFiles_data()
    {
        QTest::addColumn<QByteArray>("content");
        QTest::addColumn<bool>("warns");
        QTest::newRow("not JSON") << QByteArray("{{{") << true;
        QTest::newRow("list") << QByteArray("[1,2]") << true;
        QTest::newRow("wrong types") << QByteArray(R"({"foot":3,"kate":{"score":"x","last":5}})") << false;
        QTest::newRow("negative") << QByteArray(R"({"foot":{"score":-5,"last":"2026-01-01T00:00:00Z"}})") << false;
    }

    void ignoresBrokenFiles()
    {
        QFETCH(QByteArray, content);
        QFETCH(bool, warns);
        QFile file(m_directory->filePath("broken.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(content);
        file.close();
        if (warns) {
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression("not valid"));
        }
        QVERIFY(UsageStore(file.fileName()).isEmpty());
    }

private:
    std::unique_ptr<QTemporaryDir> m_directory;
    QString m_path;
};

QTEST_GUILESS_MAIN(TestUsageStore)
#include "tst_usagestore.moc"
