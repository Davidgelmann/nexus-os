#include "quiettimer.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestQuietTimer : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void findsNextMorning()
    {
        const QDate day(2026, 12, 23);
        QCOMPARE(QuietTimer::nextMorning(QDateTime(day, QTime(3, 0))), QDateTime(day, QTime(7, 0)));
        QCOMPARE(QuietTimer::nextMorning(QDateTime(day, QTime(7, 0))), QDateTime(day.addDays(1), QTime(7, 0)));
        QCOMPARE(QuietTimer::nextMorning(QDateTime(day, QTime(23, 0))), QDateTime(day.addDays(1), QTime(7, 0)));
    }

    void endsOnce()
    {
        QuietTimer timer(m_folder.filePath(u"once.conf"_s));
        QSignalSpy ended(&timer, &QuietTimer::ended);
        const QDateTime now = QDateTime::currentDateTime();
        timer.start(QuietTimer::ForOneHour, now);
        QCOMPARE(timer.end(), now.addSecs(3600));
        timer.check(now.addSecs(3599));
        QCOMPARE(ended.size(), 0);
        timer.check(now.addSecs(3600));
        QCOMPARE(ended.size(), 1);
        QCOMPARE(timer.mode(), QuietTimer::UntilTurnedOff);
        timer.check(now.addSecs(9999));
        QCOMPARE(ended.size(), 1);
    }

    void survivesRestart()
    {
        const QString file = m_folder.filePath(u"restart.conf"_s);
        {
            QuietTimer timer(file);
            timer.start(QuietTimer::UntilMorning);
        }
        QuietTimer again(file);
        QCOMPARE(again.mode(), QuietTimer::UntilMorning);
        QCOMPARE(again.end().toSecsSinceEpoch(),
                 QuietTimer::nextMorning(QDateTime::currentDateTime()).toSecsSinceEpoch());

        // The time ended while the session was closed.
        again.start(QuietTimer::ForOneHour, QDateTime::currentDateTime().addDays(-1));
        QuietTimer late(file);
        QSignalSpy ended(&late, &QuietTimer::ended);
        QVERIFY(ended.wait(1000));
        late.clear();
        QCOMPARE(QuietTimer(file).mode(), QuietTimer::UntilTurnedOff);
    }

private:
    QTemporaryDir m_folder;
};

QTEST_MAIN(TestQuietTimer)
#include "tst_quiettimer.moc"
