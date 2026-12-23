#include "notificationcenter.h"
#include "notificationlist.h"

#include <notificationmanager/server.h>

#include <QAbstractItemModelTester>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

using namespace Qt::StringLiterals;
using NotificationManager::Server;

namespace
{

enum Urgency : uchar {
    Normal = 1,
    Critical = 2
};

/// Sends a notification like an application does, over its own connection.
uint send(const QString &app, const QString &summary, Urgency urgency = Normal, const QString &body = {},
          uint replaces = 0, const QVariantMap &moreHints = {})
{
    static const QDBusConnection application =
        QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"application"_s);
    QDBusMessage message =
        QDBusMessage::createMethodCall(u"org.freedesktop.Notifications"_s, u"/org/freedesktop/Notifications"_s,
                                       u"org.freedesktop.Notifications"_s, u"Notify"_s);
    QVariantMap hints = moreHints;
    hints.insert(u"urgency"_s, QVariant::fromValue(uchar(urgency)));
    message.setArguments({app, replaces, QString(), summary, body, QStringList(), hints, -1});
    QDBusPendingCallWatcher call(application.asyncCall(message));
    QSignalSpy finished(&call, &QDBusPendingCallWatcher::finished);
    if (!finished.wait()) {
        return 0;
    }
    const QDBusPendingReply<uint> reply = call;
    return reply.isValid() ? reply.value() : 0;
}

QVariant value(NotificationList *list, int row, NotificationList::Role role)
{
    return list->index(row, 0).data(role);
}

QStringList summaries(NotificationList *list)
{
    QStringList result;
    for (int row = 0; row < list->count(); ++row) {
        if (!value(list, row, NotificationList::GroupRole).toBool()) {
            result.append(value(list, row, NotificationList::SummaryRole).toString());
        }
    }
    return result;
}

} // namespace

/// The real library on a private session bus.
class TestNotificationCenter : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void init()
    {
        m_center = std::make_unique<NotificationCenter>();
        QTest::qWait(10); // The library loads its models later.
        QVERIFY(m_center->serverActive());
    }

    void cleanup()
    {
        m_center->setDoNotDisturb(false);
        m_center.reset();
    }

    void showsToastAndHistory()
    {
        const QAbstractItemModelTester popups(m_center->popups());
        const QAbstractItemModelTester history(m_center->history());
        send(u"Mail"_s, u"Hello"_s);
        QCOMPARE(m_center->popups()->count(), 1);
        QCOMPARE(m_center->history()->count(), 1);
        QTRY_COMPARE(m_center->unread(), 1);
        QCOMPARE(value(m_center->popups(), 0, NotificationList::AppNameRole).toString(), u"Mail"_s);

        // Time over: only the history has it, still unread.
        m_center->popups()->expire(0);
        QCOMPARE(m_center->popups()->count(), 0);
        QCOMPARE(m_center->history()->count(), 1);
        QCOMPARE(m_center->unread(), 1);

        m_center->history()->close(0);
        QTRY_COMPARE(m_center->history()->count(), 0);
        QTRY_COMPARE(m_center->unread(), 0);
    }

    void limitsToastsAndCountsTheRest()
    {
        for (int i = 1; i <= 6; ++i) {
            send(u"App %1"_s.arg(i), u"Number %1"_s.arg(i));
            QTest::qWait(2); // The order follows the time.
        }
        QCOMPARE(summaries(m_center->popups()),
                 QStringList({u"Number 1"_s, u"Number 2"_s, u"Number 3"_s, u"Number 4"_s}));
        QTRY_COMPARE(m_center->waiting(), 2);

        // Critical ones do not wait.
        send(u"Power"_s, u"Battery empty"_s, Critical);
        QCOMPARE(summaries(m_center->popups()).first(), u"Battery empty"_s);
        QTRY_COMPARE(m_center->waiting(), 3);

        m_center->popups()->close(0);
        QTRY_COMPARE(m_center->waiting(), 2);
        QCOMPARE(m_center->popups()->count(), 4);
        m_center->history()->closeAll();
        QTRY_COMPARE(m_center->popups()->count(), 0);
        QTRY_COMPARE(m_center->waiting(), 0);
        QCOMPARE(m_center->history()->count(), 0);
    }

    void doNotDisturbHoldsBackAllButCritical()
    {
        send(u"Mail"_s, u"Before"_s);
        m_center->setDoNotDisturb(true);
        QVERIFY(Server::self().inhibited());
        QCOMPARE(m_center->popups()->count(), 0);
        send(u"Chat"_s, u"During"_s);
        send(u"Power"_s, u"Critical"_s, Critical);
        QCOMPARE(summaries(m_center->popups()), QStringList{u"Critical"_s});
        QTRY_COMPARE(m_center->unread(), 3);

        // What was held back stays in the history and does not pop up late.
        m_center->setDoNotDisturb(false);
        QVERIFY(!Server::self().inhibited());
        QCOMPARE(summaries(m_center->popups()), QStringList{u"Critical"_s});
        QCOMPARE(m_center->history()->count(), 3);
        QCOMPARE(m_center->unread(), 3);

        send(u"Mail"_s, u"After"_s);
        QCOMPARE(m_center->popups()->count(), 2);
    }

    void openHistoryMarksAllRead()
    {
        send(u"Mail"_s, u"One"_s);
        QTRY_COMPARE(m_center->unread(), 1);
        m_center->setHistoryOpen(true);
        QCOMPARE(m_center->popups()->count(), 0);
        QTRY_COMPARE(m_center->unread(), 0);

        // New ones go to the open history, without a toast.
        send(u"Mail"_s, u"Two"_s);
        QTRY_COMPARE(m_center->popups()->count(), 0);
        QTRY_COMPARE(m_center->unread(), 0);
        QCOMPARE(summaries(m_center->history()).size(), 2);

        m_center->setHistoryOpen(false);
        QTest::qWait(2); // Unread means later than this moment.
        send(u"Mail"_s, u"Three"_s);
        QCOMPARE(m_center->popups()->count(), 1);
        QTRY_COMPARE(m_center->unread(), 1);
    }

    void groupsByApplication()
    {
        for (int i = 1; i <= 4; ++i) {
            send(u"Chat"_s, u"Message %1"_s.arg(i));
            QTest::qWait(2);
        }
        send(u"Mail"_s, u"Letter"_s);
        NotificationList *history = m_center->history();
        int heading = -1;
        for (int row = 0; row < history->count(); ++row) {
            if (value(history, row, NotificationList::GroupRole).toBool()) {
                heading = row;
            }
        }
        QVERIFY(heading >= 0);
        QCOMPARE(value(history, heading, NotificationList::GroupCountRole).toInt(), 4);
        QCOMPARE(value(history, heading, NotificationList::GroupHiddenRole).toInt(), 2);
        QCOMPARE(summaries(history).size(), 3);
        QVERIFY(summaries(history).contains(u"Message 4"_s));

        history->setGroupExpanded(heading, true);
        QCOMPARE(summaries(history).size(), 5);
        QCOMPARE(value(history, heading, NotificationList::GroupHiddenRole).toInt(), 0);

        history->close(heading);
        QTRY_COMPARE(summaries(history), QStringList{u"Letter"_s});
    }

    void replacesInPlace()
    {
        const uint id = send(u"Mail"_s, u"Old"_s);
        QVERIFY(id > 0);
        QCOMPARE(send(u"Mail"_s, u"New"_s, Normal, {}, id), id);
        QCOMPARE(summaries(m_center->popups()), QStringList{u"New"_s});
    }

    void transientOnesLeaveNoHistory()
    {
        send(u"Player"_s, u"Song"_s, Normal, {}, 0, {{u"transient"_s, true}});
        QCOMPARE(m_center->popups()->count(), 1);
        QCOMPARE(m_center->unread(), 0);
        m_center->popups()->expire(0);
        QTRY_COMPARE(m_center->history()->count(), 0);
    }

    void ignoresRowsThatAreGone()
    {
        NotificationList *popups = m_center->popups();
        popups->close(-1);
        popups->expire(5);
        popups->dismiss(-1);
        popups->invokeDefault(-1);
        popups->invoke(-1, u"x"_s);
        popups->reply(-1, u"x"_s);
        popups->holdTimeout(-1);
        popups->cancelJob(-1);
        QCOMPARE(popups->count(), 0);
    }

    void makesBodySafe()
    {
        send(u"Evil"_s, u"<b>Name</b>\nsecond line"_s, Normal,
             u"<img src=\"http://example.org/x.png\" alt=\"picture\"/><b>bold</b>"_s);
        QCOMPARE(value(m_center->popups(), 0, NotificationList::BodyRole).toString(), u"picture<b>bold</b>"_s);
        QCOMPARE(value(m_center->popups(), 0, NotificationList::SpokenRole).toString(), u"picturebold"_s);
        QCOMPARE(value(m_center->popups(), 0, NotificationList::SummaryRole).toString(), u"<b>Name</b> second line"_s);
    }

private:
    std::unique_ptr<NotificationCenter> m_center;
};

QTEST_MAIN(TestNotificationCenter)
#include "tst_notificationcenter.moc"
