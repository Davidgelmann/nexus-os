#include "dbusmenu.h"
#include "fakebus.h"
#include "nexusservice.h"
#include "sessionactions.h"
#include "traymodel.h"

#include <QAbstractItemModelTester>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSignalSpy>
#include <QTest>

#include <memory>

using namespace Qt::StringLiterals;

namespace
{
// The fakes get their own connection, like another process.
QDBusConnection otherProcess(const QString &name)
{
    return QDBusConnection::connectToBus(QDBusConnection::SessionBus, name);
}

QStringList labels(const QVariantList &items)
{
    QStringList result;
    for (const QVariant &item : items) {
        result.append(item.toMap().value(u"label"_s).toString());
    }
    return result;
}

StatusNotifierItem *itemAt(const TrayModel &tray, int row)
{
    return tray.index(row).data(TrayModel::ItemRole).value<StatusNotifierItem *>();
}

void registerItem(const QDBusConnection &bus, const QString &argument)
{
    const QString watcher = StatusNotifierWatcher::serviceName();
    QDBusMessage message = QDBusMessage::createMethodCall(watcher, StatusNotifierWatcher::objectPath(), watcher,
                                                          u"RegisterStatusNotifierItem"_s);
    message << argument;
    bus.call(message, QDBus::NoBlock);
}
} // namespace

class PanelBusTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void serviceComesAndGoes()
    {
        NexusService audio;
        audio.setService(u"Audio"_s);
        QTest::qWait(50);
        QVERIFY(!audio.ready());
        QVERIFY(audio.values().isEmpty());

        QDBusConnection bus = otherProcess(u"services"_s);
        const std::unique_ptr<FakeObject> fake(createNexusObject(bus, u"Audio"_s));
        QVERIFY(bus.registerService(NexusService::busName()));
        QTRY_VERIFY(audio.ready());
        QCOMPARE(audio.values().value(u"Volume"_s).toDouble(), 0.5);
        const QVariantList outputs = audio.values().value(u"Outputs"_s).toList();
        QCOMPARE(outputs.size(), 1);
        QCOMPARE(outputs.constFirst().toMap().value(u"name"_s).toString(), u"speaker"_s);

        // An integer from JavaScript still arrives as a double.
        audio.set(u"Volume"_s, 1);
        QTRY_COMPARE(audio.values().value(u"Volume"_s), QVariant(1.0));

        // A fast series sends the first and the last value.
        fake->calls.clear();
        for (int i = 1; i <= 9; ++i) {
            audio.set(u"Volume"_s, i / 10.0);
        }
        QTRY_COMPARE(audio.values().value(u"Volume"_s), QVariant(0.9));
        QCOMPARE(fake->calls, QStringList({u"Set Volume 0.1"_s, u"Set Volume 0.9"_s}));

        QVERIFY(bus.unregisterService(NexusService::busName()));
        QTRY_VERIFY(!audio.ready());
        QVERIFY(audio.values().isEmpty());
        QDBusConnection::disconnectFromBus(u"services"_s);
    }

    void serviceFromQml()
    {
        QDBusConnection bus = otherProcess(u"services"_s);
        const std::unique_ptr<FakeObject> fake(createNexusObject(bus, u"Power"_s));
        fake->errors = {{u"Fail"_s, u"io.github.davidgelmann.Nexus1.Error.Busy"_s}};
        QVERIFY(bus.registerService(NexusService::busName()));

        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQml
            import Nexus.Panel
            NexusService {
                service: "Power"
                readonly property bool known: ready && values.Profiles.includes("balanced")
                property var results: []
                function run() {
                    call("Perform", ["suspend"], (result, error) => results = results.concat([error]));
                    call("Fail", [], (result, error) => results = results.concat([error]));
                }
            })",
                          {});
        const std::unique_ptr<QObject> power(component.create());
        QVERIFY2(power != nullptr, qPrintable(component.errorString()));
        QTRY_VERIFY(power->property("known").toBool());
        QMetaObject::invokeMethod(power.get(), "run");
        QTRY_COMPARE(power->property("results").value<QJSValue>().toVariant().toStringList(),
                     QStringList({QString(), u"io.github.davidgelmann.Nexus1.Error.Busy"_s}));
        QVERIFY(fake->calls.contains(u"Perform suspend"_s));
        QDBusConnection::disconnectFromBus(u"services"_s);
    }

    void trayItems()
    {
        TrayModel tray;
        const QAbstractItemModelTester tester(&tray);
        QVERIFY(QDBusConnection::sessionBus().interface()->isServiceRegistered(StatusNotifierWatcher::serviceName()));
        QCOMPARE(tray.count(), 0);

        QDBusConnection bus = otherProcess(u"application"_s);
        FakeObject item(bus, u"/StatusNotifierItem"_s, u"org.kde.StatusNotifierItem"_s,
                        trayItemProperties(u"Mail"_s, u"mail"_s));
        FakeObject second(bus, u"/org/ayatana/NotificationItem/chat"_s, u"org.kde.StatusNotifierItem"_s,
                          trayItemProperties(u"Chat"_s, u"chat"_s));
        registerItem(bus, bus.baseService());
        registerItem(bus, u"/org/ayatana/NotificationItem/chat"_s);
        registerItem(bus, bus.baseService());
        registerItem(bus, u"nonsense"_s);
        QTRY_COMPARE(tray.count(), 2);
        QCOMPARE(itemAt(tray, 0)->title(), u"Mail"_s);
        QCOMPARE(itemAt(tray, 0)->menuPath(), u"/Menu"_s);
        QCOMPARE(itemAt(tray, 1)->title(), u"Chat"_s);

        itemAt(tray, 0)->activate(nullptr, 5, 6);
        QTRY_VERIFY(item.calls.contains(u"Activate 5 6"_s));
        itemAt(tray, 0)->scroll(-120, false);
        QTRY_VERIFY(item.calls.contains(u"Scroll -120 vertical"_s));
        QSignalSpy menuRequested(itemAt(tray, 1), &StatusNotifierItem::menuRequested);
        second.errors = {{u"Activate"_s, u"org.freedesktop.DBus.Error.UnknownMethod"_s}};
        itemAt(tray, 1)->activate(nullptr, 0, 0);
        QTRY_COMPARE(menuRequested.count(), 1);

        // A hidden item leaves its place and comes back to it.
        item.change(u"Status"_s, u"Passive"_s);
        item.emitSignal(u"NewStatus"_s, {u"Passive"_s});
        QTRY_COMPARE(tray.count(), 1);
        item.change(u"Status"_s, u"NeedsAttention"_s);
        item.emitSignal(u"NewStatus"_s, {u"NeedsAttention"_s});
        QTRY_COMPARE(tray.count(), 2);
        QCOMPARE(itemAt(tray, 0)->title(), u"Mail"_s);
        QVERIFY(itemAt(tray, 0)->needsAttention());

        // The items go with the application.
        QDBusConnection::disconnectFromBus(u"application"_s);
        bus = QDBusConnection(QString());
    }

    void menu()
    {
        QDBusConnection bus = otherProcess(u"application2"_s);
        FakeMenu fake(bus, u"/Menu"_s);
        DBusMenu menu;
        menu.open(bus.baseService(), u"/Menu"_s);
        QVERIFY(menu.loading());
        QTRY_VERIFY(!menu.loading());
        QCOMPARE(labels(menu.items()), QStringList({u"Open window"_s, u"Show notifications"_s, u"Status"_s, QString(),
                                                    u"Synchronise"_s, u"Quit"_s}));
        const auto entry = [&menu](int index) { return menu.items().at(index).toMap(); };
        QCOMPARE(entry(1).value(u"check"_s).toString(), u"checkmark"_s);
        QVERIFY(entry(1).value(u"checked"_s).toBool());
        QVERIFY(entry(3).value(u"separator"_s).toBool());
        QVERIFY(!entry(4).value(u"enabled"_s).toBool());
        const QVariantList submenu = entry(2).value(u"submenu"_s).toList();
        QCOMPARE(labels(submenu), QStringList({u"Online"_s, u"Away"_s}));

        menu.openSubmenu(3);
        QTRY_VERIFY(fake.calls.contains(u"AboutToShow 3"_s));
        menu.trigger(32);
        QTRY_VERIFY(fake.calls.join(u'\n').contains(u"Event 32 clicked"_s));

        // The application changes the menu while it is open.
        fake.root.children.removeLast();
        fake.emitSignal(u"LayoutUpdated"_s, {2U, 0});
        QTRY_COMPARE(menu.items().size(), 5);

        QSignalSpy failed(&menu, &DBusMenu::failed);
        menu.open(bus.baseService(), u"/Missing"_s);
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(menu.items().isEmpty());
        QDBusConnection::disconnectFromBus(u"application2"_s);
    }

    void sessionActionsFollowTheirServices()
    {
        SessionActions actions;
        QTest::qWait(50);
        QVERIFY(!actions.canLock());

        QDBusConnection bus = otherProcess(u"plasma"_s);
        FakeObject shutdown(bus, u"/Shutdown"_s, u"org.kde.Shutdown"_s, {});
        FakeObject screen(bus, u"/org/freedesktop/ScreenSaver"_s, u"org.freedesktop.ScreenSaver"_s, {});
        QVERIFY(bus.registerService(u"org.kde.Shutdown"_s));
        QVERIFY(bus.registerService(u"org.freedesktop.ScreenSaver"_s));
        QTRY_VERIFY(actions.canLogOut() && actions.canLock());
        actions.lock();
        QTRY_COMPARE(screen.calls, QStringList{u"Lock"_s});
        actions.logOut();
        QTRY_COMPARE(shutdown.calls, QStringList{u"logout"_s});
        QDBusConnection::disconnectFromBus(u"plasma"_s);
    }
};

QTEST_MAIN(PanelBusTest)
#include "tst_panelbus.moc"
