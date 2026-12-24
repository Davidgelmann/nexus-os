// Fake services for tests/integration/panel.sh. Prints one line for each call.
//
// Usage: panel-fakes system      the NEXUS services and Plasma's logout service
//        panel-fakes snapshot   the recovery service, started from a snapshot
//        panel-fakes tray TITLE ICON   an application with a tray item
//        panel-fakes component NAME UNREAD   another shell component
#include "fakebus.h"

#include <QCoreApplication>
#include <QDBusMessage>
#include <QTimer>

#include <cstdio>
#include <memory>
#include <vector>

using namespace Qt::StringLiterals;

namespace
{
void print(const FakeObject &object, const QString &name)
{
    QObject::connect(&object, &FakeObject::received, &object, [name](const QString &call) {
        std::printf("%s %s\n", qPrintable(name), qPrintable(call));
        std::fflush(stdout);
    });
}
} // namespace

int main(int argc, char *argv[])
{
    const QCoreApplication app(argc, argv);
    const QStringList arguments = QCoreApplication::arguments();
    QDBusConnection bus = QDBusConnection::sessionBus();
    std::vector<std::unique_ptr<FakeObject>> objects;
    const auto add = [&objects](FakeObject *object, const QString &name) {
        objects.emplace_back(object);
        print(*object, name);
    };

    if (arguments.value(1) == "component"_L1 && arguments.size() == 4) {
        auto *component = new FakeObject(bus, u"/io/github/davidgelmann/NexusShell"_s,
                                         u"io.github.davidgelmann.NexusShell.Component"_s, {});
        component->answers = {
            {u"Status"_s, QVariantMap{{u"unread"_s, arguments.at(3).toInt()}, {u"doNotDisturb"_s, false}}}};
        add(component, arguments.at(2));
        bus.registerService("io.github.davidgelmann.NexusShell."_L1 + arguments.at(2));
    } else if (arguments.value(1) == "system"_L1) {
        for (const QString &service : {u"Network"_s, u"Audio"_s, u"Power"_s, u"Bluetooth"_s}) {
            add(createNexusObject(bus, service), service);
        }
        add(new FakeObject(bus, u"/Shutdown"_s, u"org.kde.Shutdown"_s, {}), u"Shutdown"_s);
        add(new FakeObject(bus, u"/org/freedesktop/ScreenSaver"_s, u"org.freedesktop.ScreenSaver"_s, {}),
            u"ScreenSaver"_s);
        for (const QString &name :
             {u"io.github.davidgelmann.Nexus1"_s, u"org.kde.Shutdown"_s, u"org.freedesktop.ScreenSaver"_s}) {
            if (!bus.registerService(name)) {
                std::fprintf(stderr, "cannot own %s\n", qPrintable(name));
            }
        }
    } else if (arguments.value(1) == "snapshot"_L1) {
        const QString name = u"io.github.davidgelmann.NexusRecovery1"_s;
        QDBusConnection systemBus = QDBusConnection::systemBus();
        add(new FakeObject(systemBus, u"/io/github/davidgelmann/NexusRecovery1"_s, name,
                           {{u"Supported"_s, true}, {u"BootedSnapshot"_s, u"test"_s}}),
            u"Recovery"_s);
        if (!systemBus.registerService(name)) {
            std::fprintf(stderr, "cannot own %s\n", qPrintable(name));
        }
    } else if (arguments.value(1) == "tray"_L1 && arguments.size() == 4) {
        add(new FakeObject(bus, u"/StatusNotifierItem"_s, u"org.kde.StatusNotifierItem"_s,
                           trayItemProperties(arguments.at(2), arguments.at(3))),
            u"Item"_s);
        add(new FakeMenu(bus, u"/Menu"_s), u"Menu"_s);
        const QString watcher = u"org.kde.StatusNotifierWatcher"_s;
        QDBusMessage message = QDBusMessage::createMethodCall(watcher, u"/StatusNotifierWatcher"_s, watcher,
                                                              u"RegisterStatusNotifierItem"_s);
        message << bus.baseService();
        const QDBusMessage reply = bus.call(message);
        if (reply.type() == QDBusMessage::ErrorMessage) {
            std::fprintf(stderr, "%s\n", qPrintable(reply.errorMessage()));
            return 1;
        }
    } else {
        std::fprintf(stderr, "usage: panel-fakes system | snapshot | tray TITLE ICON | component NAME UNREAD\n");
        return 2;
    }
    return QCoreApplication::exec();
}
