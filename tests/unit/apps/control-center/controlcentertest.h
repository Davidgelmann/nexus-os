#pragma once

#include "apptest.h"
#include "fixture.h"
#include "mockdisks.h"
#include "mockservices.h"
#include "privatebus.h"
#include "systemmonitor.h"

using namespace Qt::StringLiterals;

inline QVariantMap device(const char *type, const char *vendor, const char *model, const char *driver, const char *bus)
{
    return {{u"id"_s, QString::fromLatin1(model)},      {u"class"_s, QString::fromLatin1(type)},
            {u"vendor"_s, QString::fromLatin1(vendor)}, {u"model"_s, QString::fromLatin1(model)},
            {u"driver"_s, QString::fromLatin1(driver)}, {u"bus"_s, QString::fromLatin1(bus)}};
}

inline QVariantMap driver(const char *package, bool recommended, bool free)
{
    return {{u"package"_s, QString::fromLatin1(package)},
            {u"device"_s, u"GeForce RTX 4060"_s},
            {u"vendor"_s, u"NVIDIA"_s},
            {u"recommended"_s, recommended},
            {u"free"_s, free},
            {u"installed"_s, false}};
}

inline QVariantMap graphicsCard(const char *vendor, const char *model, const char *driver, const char *driverVersion,
                                const char *vulkan, bool software)
{
    return {{u"id"_s, QString::fromLatin1(model)},
            {u"vendor"_s, QString::fromLatin1(vendor)},
            {u"model"_s, QString::fromLatin1(model)},
            {u"driver"_s, QString::fromLatin1(driver)},
            {u"driverVersion"_s, QString::fromLatin1(driverVersion)},
            {u"vulkan"_s, QString::fromLatin1(vulkan)},
            {u"software"_s, software}};
}

/// The real window against stand-ins for the services.
class ControlCenterTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_bus.isValid());
        m_window = apptest::loadWindow(m_engine, "Nexus.ControlCenter");
        QVERIFY(m_window != nullptr);
        // Tall enough that nothing the test clicks is scrolled away.
        m_window->resize(1080, 2000);
        m_monitor = m_window->property("systemMonitor").value<SystemMonitor *>();
        QVERIFY(m_monitor != nullptr);
    }

    void cleanupTestCase()
    {
        m_window->hide();
        m_bus.stop();
    }

protected:
    QQuickItem *item(const char *name) { return apptest::findByName(m_window, QString::fromLatin1(name)); }

    QString text(const char *name)
    {
        const QQuickItem *found = item(name);
        return found != nullptr ? found->property("text").toString() : QString();
    }

    bool enabled(const char *name)
    {
        const QQuickItem *found = item(name);
        return found != nullptr && found->isEnabled();
    }

    /// Clicks an item once it can be used and has its final place.
    void press(const char *name)
    {
        QTRY_VERIFY(enabled(name));
        // Rendering applies pending changes of the layout.
        m_window->grabWindow();
        apptest::click(item(name));
    }

    void open(const char *page)
    {
        m_window->setProperty("currentPage", QString::fromLatin1(page));
        QTRY_VERIFY(item("pages")->property("settled").toBool());
    }

    void type(const QString &text)
    {
        for (const QChar character : text) {
            QTest::keyClick(m_window, character.toLatin1());
        }
    }

    void confirm()
    {
        press("dialogConfirm");
        QTRY_VERIFY(item("dialogConfirm") == nullptr);
    }

    /// Changes a mock in the thread it lives in.
    static void onMock(QObject *mock, const std::function<void()> &change)
    {
        QMetaObject::invokeMethod(mock, change, Qt::BlockingQueuedConnection);
    }

    /// Puts all services on the bus.
    void startServices()
    {
        m_hardware.summary = {{u"hostname"_s, u"nexus"_s},
                              {u"vendor"_s, u"Framework"_s},
                              {u"model"_s, u"Laptop 13"_s},
                              {u"chassis"_s, u"laptop"_s},
                              {u"firmwareVersion"_s, u"3.05"_s},
                              {u"cpuModel"_s, u"AMD Ryzen 7 7840U with Radeon 780M Graphics"_s},
                              {u"cpuThreads"_s, 16U},
                              {u"memoryBytes"_s, 17179869184ULL},
                              {u"architecture"_s, u"x86_64"_s},
                              {u"kernel"_s, u"7.0.0-10-generic"_s},
                              {u"virtualization"_s, QString()}};
        m_hardware.devices = {
            device("gpu", "NVIDIA", "GeForce RTX 4060", "nouveau", "pci"),
            device("network", "Realtek Semiconductor Co., Ltd.",
                   "RTL8125 2.5GbE Controller with a very long name that does not fit", "r8169", "pci"),
            device("network", "Broadcom", "BCM4360 802.11ac", "", "pci"),
            device("audio", "AMD", "Family 17h HD Audio", "snd_hda_intel", "pci"),
            device("other", "AMD", "Host bridge", "", "pci"),
        };
        m_hardware.drivers = {driver("nvidia-driver-580", true, false), driver("nvidia-driver-580-open", false, true)};
        m_gaming.steam = {{u"installed"_s, false}, {u"source"_s, QString()}, {u"desktopId"_s, QString()}};
        m_gaming.graphics = {
            graphicsCard("NVIDIA", "GeForce RTX 4060", "nvidia", "580.126.09", "1.4.312", false),
            graphicsCard("AMD", "Radeon 780M Graphics", "amdgpu", "Mesa 26.2.4", "1.4.335", false),
        };
        m_gaming.checks = {
            MockGaming::check(u"graphics-driver"_s, u"good"_s),
            MockGaming::check(u"vulkan"_s, u"good"_s),
            MockGaming::check(u"vulkan-32bit"_s, u"problem"_s, u"install"_s),
            MockGaming::check(u"architecture-32bit"_s, u"good"_s),
            MockGaming::check(u"steam"_s, u"problem"_s, u"install"_s),
            MockGaming::check(u"controllers"_s, u"advice"_s, u"install"_s),
            MockGaming::check(u"gamemode"_s, u"advice"_s, u"install"_s),
            MockGaming::check(u"overlay"_s, u"advice"_s, u"install"_s),
            MockGaming::check(u"ntsync"_s, u"unknown"_s),
            MockGaming::check(u"memory-maps"_s, u"good"_s),
        };
        m_gaming.missing = {u"steam-installer"_s,        u"steam-devices"_s, u"gamemode"_s, u"mangohud"_s,
                            u"libnvidia-gl-580:i386"_s, u"mesa-vulkan-drivers:i386"_s};
        m_updates.updates = {{{u"id"_s, u"a"_s}}, {{u"id"_s, u"b"_s}}, {{u"id"_s, u"c"_s}}};
        m_updates.rebootRequired = true;
        m_recovery.snapshots = {
            MockRecovery::snapshot(u"s2"_s, u"update"_s, u"Before 14 updates"_s, 1789000000),
            MockRecovery::snapshot(u"s1"_s, u"manual"_s, u"Fresh installation"_s, 1788000000),
        };
        QVERIFY(m_bus.publish(m_nexus, u"/io/github/davidgelmann/Nexus1/Hardware"_s, &m_hardware));
        QVERIFY(m_bus.publish(m_nexus, u"/io/github/davidgelmann/Nexus1/Gaming"_s, &m_gaming));
        QVERIFY(m_bus.publish(m_nexus, u"/io/github/davidgelmann/Nexus1/Updates"_s, &m_updates));
        QVERIFY(m_bus.publish(m_nexus, u"/io/github/davidgelmann/NexusRecovery1"_s, &m_recovery));
        QVERIFY(m_bus.publish(m_nexus, u"/org/freedesktop/UDisks2"_s, &m_disks));
        for (const auto &name : {u"io.github.davidgelmann.Nexus1"_s, u"io.github.davidgelmann.NexusRecovery1"_s,
                                 u"org.freedesktop.UDisks2"_s}) {
            QVERIFY(m_nexus.registerService(name));
        }
    }

    apptest::TemporaryHome m_home;
    PrivateBus m_bus;
    QDBusConnection m_nexus = m_bus.connection(u"nexus"_s);
    MockHardware m_hardware{m_nexus, u"/io/github/davidgelmann/Nexus1/Hardware"_s,
                            u"io.github.davidgelmann.Nexus1.Hardware"_s};
    MockGaming m_gaming{m_nexus, u"/io/github/davidgelmann/Nexus1/Gaming"_s,
                        u"io.github.davidgelmann.Nexus1.Gaming"_s};
    MockUpdates m_updates{m_nexus, u"/io/github/davidgelmann/Nexus1/Updates"_s,
                          u"io.github.davidgelmann.Nexus1.Updates"_s};
    MockRecovery m_recovery{m_nexus, u"/io/github/davidgelmann/NexusRecovery1"_s,
                            u"io.github.davidgelmann.NexusRecovery1"_s};
    MockDisks m_disks;
    QQmlApplicationEngine m_engine;
    QQuickWindow *m_window = nullptr;
    SystemMonitor *m_monitor = nullptr;
};
