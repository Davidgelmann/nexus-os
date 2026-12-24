#include "componentservice.h"
#include "remotecomponent.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingReply>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

/// A component in another program, seen from the bus.
class OtherComponent : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.davidgelmann.NexusShell.Component")

public:
    QStringList calls;
    QVariantMap state{{u"unread"_s, 3}};

public Q_SLOTS:
    Q_SCRIPTABLE void Toggle(const QString &view) { calls.append("Toggle "_L1 + view); }
    Q_SCRIPTABLE void Show(const QString &view) { calls.append("Show "_L1 + view); }
    Q_SCRIPTABLE void Hide() { calls.append(u"Hide"_s); }
    Q_SCRIPTABLE QVariantMap Status() const { return state; }

Q_SIGNALS:
    Q_SCRIPTABLE void StatusChanged(const QVariantMap &status);
};

/// Runs on a private bus, see CMakeLists.txt.
class TestComponents : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase() { QVERIFY(m_other.isConnected()); }

    void serviceAnswers()
    {
        ComponentService &service = ComponentService::instance();
        QCOMPARE(service.registerAs(u"Mine"_s), ComponentService::Registration::Done);

        // Called from the second connection, as another program would.
        const auto call = [this](const QString &method, const QVariantList &arguments = {}) {
            QDBusMessage message =
                QDBusMessage::createMethodCall(ComponentService::serviceName(u"Mine"_s), ComponentService::objectPath(),
                                               ComponentService::interfaceName(), method);
            message.setArguments(arguments);
            return m_other.asyncCall(message);
        };
        QSignalSpy toggled(&service, &ComponentService::toggleRequested);
        QSignalSpy shown(&service, &ComponentService::showRequested);
        QSignalSpy hidden(&service, &ComponentService::hideRequested);
        call(u"Toggle"_s, {u""_s});
        call(u"Show"_s, {u"history"_s});
        call(u"Hide"_s);
        QTRY_COMPARE(hidden.count(), 1);
        QCOMPARE(toggled.count(), 1);
        QCOMPARE(shown.count(), 1);
        QCOMPARE(shown[0][0].toString(), u"history"_s);

        const QSignalSpy changed(&service, &ComponentService::statusChanged);
        const QVariantMap status{{u"unread"_s, 7}};
        service.setStatus(status);
        service.setStatus(status);
        QCOMPARE(changed.count(), 1);
        const QDBusPendingReply<QVariantMap> reply = call(u"Status"_s);
        QTRY_VERIFY(reply.isFinished());
        QCOMPARE(reply.value(), status);
    }

    void secondCopyIsRefused()
    {
        const QString name = ComponentService::serviceName(u"Taken"_s);
        QVERIFY(m_other.registerService(name));
        QCOMPARE(ComponentService::instance().registerAs(u"Taken"_s), ComponentService::Registration::AlreadyRunning);
        QVERIFY(m_other.unregisterService(name));
    }

    void remoteFollowsComponent()
    {
        RemoteComponent remote;
        remote.setComponent(u"Friend"_s);
        QVERIFY(!remote.available());
        QVERIFY(remote.status().isEmpty());
        const QSignalSpy availability(&remote, &RemoteComponent::availableChanged);

        // It starts later.
        OtherComponent other;
        start(other);
        QTRY_VERIFY(remote.available());
        QTRY_COMPARE(remote.status().value(u"unread"_s).toInt(), 3);

        remote.toggle();
        remote.show(u"history"_s);
        remote.hide();
        QTRY_COMPARE(other.calls, QStringList({u"Toggle "_s, u"Show history"_s, u"Hide"_s}));

        Q_EMIT other.StatusChanged({{u"unread"_s, 9}});
        QTRY_COMPARE(remote.status().value(u"unread"_s).toInt(), 9);

        stop();
        QTRY_VERIFY(!remote.available());
        QVERIFY(remote.status().isEmpty());

        start(other);
        QTRY_VERIFY(remote.available());
        QTRY_COMPARE(remote.status().value(u"unread"_s).toInt(), 3);
        QCOMPARE(availability.count(), 3);
        stop();
    }

    void remoteFindsRunningComponent()
    {
        OtherComponent other;
        start(other);
        RemoteComponent remote;
        remote.setComponent(u"Friend"_s);
        QTRY_VERIFY(remote.available());
        QTRY_COMPARE(remote.status().value(u"unread"_s).toInt(), 3);
        // Another name must not keep the old state.
        remote.setComponent(u"Nobody"_s);
        QVERIFY(!remote.available());
        QVERIFY(remote.status().isEmpty());
        Q_EMIT other.StatusChanged({{u"unread"_s, 9}});
        QTest::qWait(100);
        QVERIFY(remote.status().isEmpty());
        stop();
    }

    void callWithoutComponentOnlyWarns()
    {
        RemoteComponent remote;
        remote.setComponent(u"Nobody"_s);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Nobody.*Toggle.*failed"));
        remote.toggle();
        QTest::qWait(200);
        QVERIFY(!remote.available());
    }

private:
    void start(OtherComponent &component)
    {
        QVERIFY(
            m_other.registerObject(ComponentService::objectPath(), &component,
                                   QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals));
        QVERIFY(m_other.registerService(ComponentService::serviceName(u"Friend"_s)));
    }

    void stop()
    {
        QVERIFY(m_other.unregisterService(ComponentService::serviceName(u"Friend"_s)));
        m_other.unregisterObject(ComponentService::objectPath());
    }

    QDBusConnection m_other = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"other"_s);
};

QTEST_GUILESS_MAIN(TestComponents)
#include "tst_components.moc"
