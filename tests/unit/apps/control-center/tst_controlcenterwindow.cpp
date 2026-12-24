#include "apptest.h"
#include "fixture.h"
#include "mockdisks.h"
#include "mockservices.h"
#include "privatebus.h"
#include "processmodel.h"
#include "systemmonitor.h"

#include <QProcess>

#include <cmath>

using namespace Qt::StringLiterals;

namespace
{

QVariantMap device(const char *type, const char *vendor, const char *model, const char *driver, const char *bus)
{
    return {{u"id"_s, QString::fromLatin1(model)},      {u"class"_s, QString::fromLatin1(type)},
            {u"vendor"_s, QString::fromLatin1(vendor)}, {u"model"_s, QString::fromLatin1(model)},
            {u"driver"_s, QString::fromLatin1(driver)}, {u"bus"_s, QString::fromLatin1(bus)}};
}

QVariantMap driver(const char *package, bool recommended, bool free)
{
    return {{u"package"_s, QString::fromLatin1(package)},
            {u"device"_s, u"GeForce RTX 4060"_s},
            {u"vendor"_s, u"NVIDIA"_s},
            {u"recommended"_s, recommended},
            {u"free"_s, free},
            {u"installed"_s, false}};
}

/// A minute of values that look like a computer in use.
void fillMonitor(SystemMonitor *monitor)
{
    SystemSample sample;
    sample.time = std::chrono::steady_clock::now() - std::chrono::seconds(62);
    sample.uptime = 100000;
    sample.memory = {
        .total = 16ULL << 30U, .available = 9ULL << 30U, .swapTotal = 4ULL << 30U, .swapFree = 3ULL << 30U};
    sample.battery = Battery{.level = 76, .state = u"Discharging"_s};
    for (int core = -1; core < 8; ++core) {
        sample.cpu.insert(core, {});
    }
    sample.network.insert(u"eth0"_s, {});
    sample.disks.insert(u"sda"_s, {});
    for (int i = 0; i < 62; ++i) {
        monitor->addSample(sample);
        sample.time += std::chrono::seconds(1);
        for (auto it = sample.cpu.begin(); it != sample.cpu.end(); ++it) {
            const double wave = std::sin(i * 0.23 + it.key()) + std::sin(i * 0.71 + 2 * it.key());
            it->total += 1000;
            it->idle += static_cast<quint64>(650 - 150 * wave);
        }
        sample.memory.available -= static_cast<quint64>(20) << 20U;
        sample.network[u"eth0"_s].in += static_cast<quint64>(3e6 * (1.2 + std::sin(i * 0.31)));
        sample.network[u"eth0"_s].out += static_cast<quint64>(4e5 * (1.2 + std::sin(i * 0.52)));
        sample.disks[u"sda"_s].in += i % 9 == 0 ? 60000000 : 500000;
        sample.disks[u"sda"_s].out += i % 7 == 0 ? 25000000 : 900000;
        sample.temperatures = {{.label = u"Processor"_s, .celsius = 58 + 8 * std::sin(i * 0.2), .critical = 100},
                               {.label = u"Graphics"_s, .celsius = 101 + std::sin(i * 0.4), .critical = 100},
                               {.label = u"Disk"_s, .celsius = 38 + std::sin(i * 0.1)}};
    }
}

} // namespace

/// The real window against stand-ins for the services.
class TestControlCenterWindow : public QObject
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

    void saysWhatIsMissing()
    {
        QTRY_VERIFY(m_monitor->isReady());
        QVERIFY(m_monitor->isActive());
        QVERIFY(text("unchecked").contains(u"updates, drivers, snapshots"_s));
        QCOMPARE(text("updateText"), u"The update service does not answer."_s);
        open("hardware");
        QVERIFY(item("hardwareMissing") != nullptr);
        QVERIFY(item("driverCard") == nullptr);
        open("recovery");
        QCOMPARE(item("recoveryReason")->property("title").toString(), u"The recovery service is not available"_s);
        QVERIFY(item("createSnapshot") == nullptr);
        QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR), u"control-center-missing"_s));
        open("storage");
        QTRY_COMPARE(text("disksText"), u"The disk service (UDisks2) does not answer."_s);
    }

    void followsServices()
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
        m_updates.updates = {{{u"id"_s, u"a"_s}}, {{u"id"_s, u"b"_s}}, {{u"id"_s, u"c"_s}}};
        m_updates.rebootRequired = true;
        m_recovery.snapshots = {
            MockRecovery::snapshot(u"s2"_s, u"update"_s, u"Before 14 updates"_s, 1789000000),
            MockRecovery::snapshot(u"s1"_s, u"manual"_s, u"Fresh installation"_s, 1788000000),
        };
        QVERIFY(m_bus.publish(m_nexus, u"/io/github/davidgelmann/Nexus1/Hardware"_s, &m_hardware));
        QVERIFY(m_bus.publish(m_nexus, u"/io/github/davidgelmann/Nexus1/Updates"_s, &m_updates));
        QVERIFY(m_bus.publish(m_nexus, u"/io/github/davidgelmann/NexusRecovery1"_s, &m_recovery));
        QVERIFY(m_bus.publish(m_nexus, u"/org/freedesktop/UDisks2"_s, &m_disks));
        for (const auto &name : {u"io.github.davidgelmann.Nexus1"_s, u"io.github.davidgelmann.NexusRecovery1"_s,
                                 u"org.freedesktop.UDisks2"_s}) {
            QVERIFY(m_nexus.registerService(name));
        }
        open("overview");
        open("storage");
        QTRY_VERIFY(apptest::findByText(m_window, u"Samsung SSD 990 PRO"_s) != nullptr);
        open("overview");
        QTRY_COMPARE(text("updateText"), u"3 updates are waiting."_s);
        QTRY_VERIFY(apptest::findByText(m_window, u"BCM4360 802.11ac has no driver"_s) != nullptr);
        QVERIFY(apptest::findByText(m_window, u"Restart to finish updating"_s) != nullptr);
        QVERIFY(apptest::findByText(m_window, u"Seagate ST2000DM008 reports a fault"_s) != nullptr);
        QVERIFY(item("unchecked") == nullptr);
        QVERIFY(item("batteryTile") == nullptr);
        // The Update Center is not installed in the test's home.
        apptest::click(apptest::findByText(m_window, u"Details"_s));
        QTRY_VERIFY(apptest::findByText(m_window, u"The Update Center is not installed."_s) != nullptr);
        apptest::click(apptest::findByText(m_window, u"Look for drivers"_s));
        QCOMPARE(m_window->property("currentPage").toString(), u"hardware"_s);
    }

    void installsDriver()
    {
        open("hardware");
        QTRY_VERIFY(enabled("install-nvidia-driver-580"));

        // Refused by the person, before and after the job began.
        onMock(&m_hardware, [this] { m_hardware.nextError = u"NotAuthorized"_s; });
        press("install-nvidia-driver-580");
        QTRY_VERIFY(text("hardwareMessage").contains(u"permission was not given"_s));
        QVERIFY(!item("hardwareMessage")->property("error").toBool());
        onMock(&m_hardware, [this] {
            m_hardware.finishEarly = true;
            m_hardware.jobError = u"io.github.davidgelmann.Nexus1.Error.NotAuthorized"_s;
        });
        QTRY_VERIFY(enabled("install-nvidia-driver-580"));
        press("install-nvidia-driver-580");
        QTRY_VERIFY(text("hardwareMessage").contains(u"permission was not given"_s));

        // A fault.
        onMock(&m_hardware, [this] {
            m_hardware.finishEarly = false;
            m_hardware.jobError = u"io.github.davidgelmann.Nexus1.Error.Failed"_s;
        });
        QTRY_VERIFY(enabled("install-nvidia-driver-580"));
        press("install-nvidia-driver-580");
        QTRY_VERIFY(apptest::findByText(m_window, u"Downloading packages"_s) != nullptr);
        QVERIFY(!enabled("install-nvidia-driver-580-open"));
        QVERIFY(!enabled("refreshHardware"));
        onMock(&m_hardware, [this] { m_hardware.finish(); });
        QTRY_VERIFY(text("hardwareMessage").contains(u"could not be installed. details"_s));
        QVERIFY(item("hardwareMessage")->property("error").toBool());

        // It works.
        onMock(&m_hardware, [this] {
            m_hardware.finishEarly = true;
            m_hardware.jobError.clear();
        });
        press("install-nvidia-driver-580");
        QTRY_VERIFY(text("hardwareMessage").contains(u"is installed"_s));
        QTRY_VERIFY(item("install-nvidia-driver-580") == nullptr);

        QTRY_VERIFY(enabled("refreshHardware"));
        onMock(&m_hardware, [this] {
            m_hardware.nextError = u"NotAvailable"_s;
            m_hardware.drivers = {driver("nvidia-driver-580", true, false),
                                  driver("nvidia-driver-580-open", false, true)};
        });
        press("refreshHardware");
        QTRY_VERIFY(apptest::findByText(m_window, u"Drivers could not be listed. The service does not answer."_s));
        apptest::click(apptest::findByText(m_window, u"Try again"_s));
        QTRY_VERIFY(enabled("install-nvidia-driver-580"));
        int refreshes = 0;
        onMock(&m_hardware, [&] { refreshes = m_hardware.refreshes; });
        QCOMPARE(refreshes, 1);
        QMetaObject::invokeMethod(item("hardwareMessage"), "dismissed");
    }

    void managesSnapshots()
    {
        open("recovery");
        QTRY_VERIFY(item("createSnapshot") != nullptr);
        press("createSnapshot");
        QTRY_VERIFY(item("dialogConfirm") != nullptr);
        QVERIFY(!enabled("dialogConfirm"));
        type(u"Before the printer driver"_s);
        QTest::keyClick(m_window, Qt::Key_Return);
        QTRY_VERIFY(apptest::findByText(m_window, u"Before the printer driver"_s) != nullptr);
        QTRY_COMPARE(text("recoveryMessage"), u"The snapshot is ready."_s);
        QTRY_VERIFY(item("dialogConfirm") == nullptr);

        // Nothing happens without the answer.
        press("delete-new");
        QTRY_VERIFY(item("dialogCancel") != nullptr);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(item("dialogCancel") == nullptr);
        QVERIFY(item("delete-new") != nullptr);
        onMock(&m_recovery, [this] { m_recovery.nextError = u"NotAuthorized"_s; });
        press("delete-new");
        confirm();
        QTRY_VERIFY(text("recoveryMessage").contains(u"permission was not given"_s));
        QTRY_VERIFY(enabled("delete-new"));
        press("delete-new");
        confirm();
        QTRY_VERIFY(item("delete-new") == nullptr);

        press("restore-s1");
        QTRY_VERIFY(item("dialogConfirm") != nullptr);
        QTRY_COMPARE(m_window->findChild<QQuickItem *>(u"restoreDialog"_s)->opacity(), 1.0);
        QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR), u"control-center-restore-dialog"_s));
        confirm();
        QTRY_VERIFY(item("pendingCard") != nullptr);
        QVERIFY(!enabled("delete-s1"));
        QTRY_VERIFY(enabled("cancelRestore"));
        press("cancelRestore");
        QTRY_VERIFY(item("pendingCard") == nullptr);
        QTRY_VERIFY(enabled("delete-s1"));

        onMock(&m_recovery, [this] { m_recovery.setSupported(false, u"The system disk does not use Btrfs."_s); });
        QTRY_VERIFY(item("recoveryReason") != nullptr);
        QCOMPARE(text("recoveryReason"), u"The system disk does not use Btrfs."_s);
        QVERIFY(item("createSnapshot") == nullptr);
        open("overview");
        QVERIFY(apptest::findByText(m_window, u"Snapshots do not work on this computer"_s) != nullptr);
        onMock(&m_recovery, [this] {
            m_recovery.setSupported(true, {});
            m_recovery.RestoreSnapshot(u"s1"_s);
        });
    }

    void endsProgram()
    {
        QProcess child;
        // The name is unlike everything else that runs.
        const QString program = m_home.path() + "/nexusvictim"_L1;
        QVERIFY(QFile::copy(QStandardPaths::findExecutable(u"bash"_s), program));
        // Waits for a line that never comes.
        child.start(program, {u"-c"_s, u"read line"_s});
        QVERIFY2(child.waitForStarted(), qPrintable(child.errorString()));
        open("processes");
        auto *model = m_window->findChild<ProcessModel *>(u"processModel"_s);
        QVERIFY(model != nullptr);
        QVERIFY(model->isActive());
        item("processSearch")->forceActiveFocus(Qt::TabFocusReason);
        type(u"nexusvictim"_s);
        QTRY_COMPARE(model->rowCount(), 1);
        QVERIFY(!enabled("endButton"));
        // The keyboard alone is enough.
        QTest::keyClick(m_window, Qt::Key_Down);
        QTRY_VERIFY(enabled("endButton"));
        QTest::keyClick(m_window, Qt::Key_Delete);
        QTRY_VERIFY(item("dialogConfirm") != nullptr);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(item("dialogConfirm") == nullptr);
        QCOMPARE(child.state(), QProcess::Running);
        press("endButton");
        confirm();
        QTRY_COMPARE(child.state(), QProcess::NotRunning);
        QTRY_COMPARE(model->rowCount(), 0);
        QVERIFY(!enabled("endButton"));
        model->setSearch({});
        item("processSearch")->setProperty("text", QString());
        open("overview");
        QVERIFY(!model->isActive());
    }

    void stopsMeasuringWhenHidden()
    {
        m_window->hide();
        QTRY_VERIFY(!m_monitor->isActive());
        m_window->show();
        QTRY_VERIFY(m_monitor->isActive());
    }

    void cleanupTestCase()
    {
        m_window->hide();
        m_bus.stop();
    }

    void pictures_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::addColumn<QString>("suffix");
        QTest::newRow("wide") << QSize(1080, 720) << QString();
        QTest::newRow("narrow") << QSize(480, 720) << u"-narrow"_s;
        QTest::newRow("tall") << QSize(1080, 2000) << u"-tall"_s;
    }

    void pictures()
    {
        QFETCH(const QSize, size);
        QFETCH(const QString, suffix);
        QVERIFY(writeFixture(m_home.path(), u"cache/app/data"_s, QByteArray(3000000, 'x')));
        m_monitor->setActive(false);
        fillMonitor(m_monitor);
        QCOMPARE(m_monitor->processorHistory().size(), 61);
        m_window->resize(size);
        auto *theme = m_engine.singletonInstance<QObject *>("Nexus.UI", "Theme");
        QVERIFY(theme != nullptr);
        // Nothing moves, so a picture needs no long wait.
        theme->setProperty("reducedMotion", true);
        constexpr int light = 1;
        constexpr int dark = 2;
        for (const auto &[value, mode] : {std::pair{light, u"light"_s}, {dark, u"dark"_s}}) {
            theme->setProperty("mode", value);
            for (const char *page : {"overview", "performance", "processes", "storage", "hardware", "recovery"}) {
                open(page);
                QTest::qWait(150);
                QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR),
                                             "control-center-"_L1 + QLatin1StringView(page) + suffix + u'-' + mode));
            }
        }
        open("performance");
        apptest::click(apptest::findByText(m_window, u"Cores"_s));
        QTest::qWait(300);
        QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR), "control-center-cores"_L1 + suffix));
        apptest::click(apptest::findByText(m_window, u"Total"_s));
        m_monitor->setActive(true);
    }

private:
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

    apptest::TemporaryHome m_home;
    PrivateBus m_bus;
    QDBusConnection m_nexus = m_bus.connection(u"nexus"_s);
    MockHardware m_hardware{m_nexus, u"/io/github/davidgelmann/Nexus1/Hardware"_s,
                            u"io.github.davidgelmann.Nexus1.Hardware"_s};
    MockUpdates m_updates{m_nexus, u"/io/github/davidgelmann/Nexus1/Updates"_s,
                          u"io.github.davidgelmann.Nexus1.Updates"_s};
    MockRecovery m_recovery{m_nexus, u"/io/github/davidgelmann/NexusRecovery1"_s,
                            u"io.github.davidgelmann.NexusRecovery1"_s};
    MockDisks m_disks;
    QQmlApplicationEngine m_engine;
    QQuickWindow *m_window = nullptr;
    SystemMonitor *m_monitor = nullptr;
};

QTEST_MAIN(TestControlCenterWindow)
#include "tst_controlcenterwindow.moc"
