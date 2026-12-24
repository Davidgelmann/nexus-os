#include "computerinfo.h"
#include "fixture.h"
#include "systemmonitor.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

/// Parsers of /proc and the values that the graphs show.
class TestSystemMonitor : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void cpuTimes()
    {
        const auto times = procparser::cpuTimes("cpu  100 0 50 800 50 0 0 0 40 0\n"
                                                "cpu0 50 0 25 400 25 0 0 0 20 0\n"
                                                "cpu12 1 2 3 4\n"
                                                "cpux 1 2 3 4 5\ncpu3\nintr 123 0\n\n");
        QCOMPARE(times.keys(), (QList<int>{-1, 0, 12}));
        // Guest time is part of user time and not counted again.
        QCOMPARE(times[-1].total, 1000U);
        QCOMPARE(times[-1].idle, 850U);
        QCOMPARE(procparser::cpuUsage({.total = 1000, .idle = 850}, {.total = 1100, .idle = 925}), 0.25);
        QCOMPARE(procparser::cpuUsage({.total = 1000, .idle = 850}, {.total = 1000, .idle = 850}), 0.0);
        QCOMPARE(procparser::cpuUsage({.total = 1000, .idle = 850}, {.total = 1010, .idle = 840}), 1.0);
        QVERIFY(procparser::cpuTimes({}).isEmpty());
    }

    void memory()
    {
        const auto memory = procparser::memory("MemTotal:       1000 kB\nMemFree: 10 kB\nMemAvailable:    400 kB\n"
                                               "SwapTotal: 200 kB\nSwapFree: 900 kB\nnonsense\nHugePages_Total: 0\n");
        QCOMPARE(memory.total, 1000U * 1024);
        QCOMPARE(memory.available, 400U * 1024);
        // More free than there is would make the use negative.
        QCOMPARE(memory.swapFree, memory.swapTotal);
        QCOMPARE(procparser::memory({}).total, 0U);
    }

    void traffic()
    {
        const auto network =
            procparser::networkTraffic("Inter-|   Receive          |  Transmit\n"
                                       " face |bytes    packets errs drop fifo frame compressed multicast|bytes ...\n"
                                       "    lo:  10 1 0 0 0 0 0 0 10 1 0 0 0 0 0 0\n"
                                       "wlp2s0:12345678901 1 0 0 0 0 0 0 77 1 0 0 0 0 0 0\n"
                                       "broken: 1 2\n");
        QCOMPARE(network.size(), 2);
        QCOMPARE(network[u"wlp2s0"_s].in, 12345678901U);
        QCOMPARE(network[u"wlp2s0"_s].out, 77U);

        const auto disks = procparser::diskTraffic(" 259 0 nvme0n1 10 0 100 5 20 0 300 9 0 0 0\n"
                                                   " 259 1 nvme0n1p1 10 0 100 5 20 0 300 9 0 0 0\n 7 0 loop0 1\n",
                                                   {u"nvme0n1"_s});
        QCOMPARE(disks.size(), 1);
        QCOMPARE(disks[u"nvme0n1"_s].in, 51200U);
        QCOMPARE(disks[u"nvme0n1"_s].out, 153600U);
    }

    void modelName()
    {
        QCOMPARE(joinModel(u"LENOVO\n"_s, u"ThinkPad X1\n"_s), u"LENOVO ThinkPad X1"_s);
        QCOMPARE(joinModel(u"Dell"_s, u"Dell XPS 13"_s), u"Dell XPS 13"_s);
        QCOMPARE(joinModel(u"To Be Filled By O.E.M."_s, u"Default string"_s), QString());
        QCOMPARE(joinModel({}, {}), QString());
    }

    void readsFixture()
    {
        const QTemporaryDir folder;
        const QString root = folder.path();
        QVERIFY(writeFixture(root, u"proc/stat"_s, "cpu  1 0 0 1\ncpu0 1 0 0 1\n"));
        QVERIFY(writeFixture(root, u"proc/uptime"_s, "3661.55 100.00\n"));
        QVERIFY(writeFixture(root, u"proc/net/dev"_s,
                             "lo: 1 0 0 0 0 0 0 0 1\n eth0: 5 0 0 0 0 0 0 0 6\n docker0: 7 0 0 0 0 0 0 0 8\n"));
        QVERIFY(writeFixture(root, u"sys/class/net/eth0/device/id"_s, "1"));
        QVERIFY(writeFixture(root, u"sys/class/net/docker0/id"_s, "1"));
        const QString hwmon = u"sys/class/hwmon/"_s;
        QVERIFY(writeFixture(root, hwmon + "hwmon0/name"_L1, "coretemp\n"));
        QVERIFY(writeFixture(root, hwmon + "hwmon0/temp1_input"_L1, "45500\n"));
        QVERIFY(writeFixture(root, hwmon + "hwmon0/temp1_label"_L1, "Package id 0\n"));
        QVERIFY(writeFixture(root, hwmon + "hwmon0/temp1_crit"_L1, "100000\n"));
        QVERIFY(writeFixture(root, hwmon + "hwmon0/temp2_input"_L1, "44000\n"));
        QVERIFY(writeFixture(root, hwmon + "hwmon0/temp2_label"_L1, "Core 0\n"));
        for (const auto chip : {"hwmon1/"_L1, "hwmon2/"_L1}) {
            QVERIFY(writeFixture(root, hwmon + chip + "name"_L1, "nvme\n"));
            QVERIFY(writeFixture(root, hwmon + chip + "temp1_input"_L1, "38000\n"));
            QVERIFY(writeFixture(root, hwmon + chip + "temp1_label"_L1, "Composite\n"));
        }
        QVERIFY(writeFixture(root, hwmon + "hwmon3/name"_L1, "broken\n"));
        QVERIFY(writeFixture(root, hwmon + "hwmon3/temp1_input"_L1, "-128000\n"));
        QVERIFY(writeFixture(root, hwmon + "hwmon3/temp2_input"_L1, ""));
        const QString power = u"sys/class/power_supply/"_s;
        QVERIFY(writeFixture(root, power + "A_mouse/type"_L1, "Battery\n"));
        QVERIFY(writeFixture(root, power + "A_mouse/scope"_L1, "Device\n"));
        QVERIFY(writeFixture(root, power + "A_mouse/capacity"_L1, "10\n"));
        QVERIFY(writeFixture(root, power + "BAT0/type"_L1, "Battery\n"));
        QVERIFY(writeFixture(root, power + "BAT0/capacity"_L1, "82\n"));
        QVERIFY(writeFixture(root, power + "BAT0/status"_L1, "Discharging\n"));

        const SystemSample sample = readSystemSample({.proc = root + "/proc"_L1, .sys = root + "/sys"_L1});
        QCOMPARE(sample.uptime, 3661.55);
        QCOMPARE(sample.network.keys(), QStringList{u"eth0"_s});
        QCOMPARE(sample.temperatures.size(), 3);
        QCOMPARE(sample.temperatures[0].label, u"Processor"_s);
        QCOMPARE(sample.temperatures[0].celsius, 45.5);
        QCOMPARE(sample.temperatures[0].critical, 100.0);
        QCOMPARE(sample.temperatures[2].label, u"Disk 2"_s);
        QVERIFY(sample.battery.has_value());
        const Battery battery = sample.battery.value_or(Battery{});
        QCOMPARE(battery.level, 82);
        QCOMPARE(battery.state, u"Discharging"_s);

        // Nothing there at all.
        const SystemSample empty = readSystemSample({.proc = root + "/no"_L1, .sys = root + "/no"_L1});
        QVERIFY(empty.cpu.isEmpty());
        QVERIFY(!empty.battery);
    }

    void ratesAndHistory()
    {
        SystemMonitor monitor;
        SystemSample sample;
        sample.time = std::chrono::steady_clock::now();
        sample.cpu = {
            {-1, {.total = 100, .idle = 100}}, {0, {.total = 50, .idle = 50}}, {1, {.total = 50, .idle = 50}}};
        sample.memory = {.total = 1000, .available = 750};
        sample.network = {{u"eth0"_s, {.in = 5000, .out = 0}}};
        monitor.addSample(sample);
        QVERIFY(!monitor.isReady());

        sample.time += std::chrono::seconds(2);
        sample.cpu = {
            {-1, {.total = 200, .idle = 150}}, {0, {.total = 100, .idle = 50}}, {1, {.total = 100, .idle = 100}}};
        sample.network = {{u"eth0"_s, {.in = 9000, .out = 200}}, {u"usb0"_s, {.in = 99999, .out = 99999}}};
        monitor.addSample(sample);
        QCOMPARE(monitor.processor(), 0.5);
        QCOMPARE(monitor.coreCount(), 2);
        QCOMPARE(monitor.coreHistories()[0].value<QList<double>>(), QList<double>{1.0});
        QCOMPARE(monitor.memoryHistory(), QList<double>{0.25});
        // Two seconds passed, and the new device has no rate yet.
        QCOMPARE(monitor.receivedHistory(), QList<double>{2000});
        QCOMPARE(monitor.sentHistory(), QList<double>{100});

        // The interface was reset and a core was switched off.
        sample.time += std::chrono::seconds(1);
        sample.network = {{u"eth0"_s, {.in = 10, .out = 10}}};
        sample.cpu.remove(1);
        monitor.addSample(sample);
        QCOMPARE(monitor.receivedHistory().constLast(), 0.0);
        QCOMPARE(monitor.coreCount(), 1);

        for (int i = 0; i < 100; ++i) {
            sample.time += std::chrono::seconds(1);
            monitor.addSample(sample);
        }
        QCOMPARE(monitor.processorHistory().size(), SystemMonitor::historyLength());

        // The window was hidden for a while.
        sample.time += std::chrono::minutes(1);
        monitor.addSample(sample);
        QVERIFY(monitor.processorHistory().isEmpty());
    }

    void readsThisComputerOnlyWhileActive()
    {
        SystemMonitor monitor;
        monitor.setInterval(std::chrono::milliseconds(30));
        QSignalSpy samples(&monitor, &SystemMonitor::sampled);
        monitor.setActive(true);
        QTRY_VERIFY(monitor.processorHistory().size() >= 3);
        QVERIFY(monitor.memoryTotal() > 0);
        QVERIFY(monitor.uptime() > 0);
        QVERIFY(monitor.coreCount() > 0);
        monitor.setActive(false);
        samples.clear();
        QTest::qWait(150);
        QCOMPARE(samples.count(), 0);
    }
};

QTEST_GUILESS_MAIN(TestSystemMonitor)
#include "tst_systemmonitor.moc"
