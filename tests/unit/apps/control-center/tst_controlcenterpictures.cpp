#include "controlcentertest.h"

#include <cmath>

namespace
{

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

/// Every page in both modes and three sizes, for review by a person.
class TestControlCenterPictures : public ControlCenterTest
{
    Q_OBJECT

private Q_SLOTS:
    void waitsForServices()
    {
        startServices();
        for (const auto &[page, sign] : {std::pair{"overview", u"3 updates are waiting."_s},
                                         {"storage", u"Samsung SSD 990 PRO"_s},
                                         {"hardware", u"NVIDIA GeForce RTX 4060"_s},
                                         {"gaming", u"A few things are missing"_s},
                                         {"recovery", u"Fresh installation"_s}}) {
            open(page);
            QTRY_VERIFY(apptest::findByText(m_window, sign) != nullptr);
        }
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
            for (const char *page : {"overview", "performance", "processes", "storage", "hardware", "gaming", "recovery"}) {
                open(page);
                QTest::qWait(100);
                QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR),
                                             "control-center-"_L1 + QLatin1StringView(page) + suffix + u'-' + mode));
            }
        }
        open("performance");
        apptest::click(apptest::findByText(m_window, u"Cores"_s));
        QTest::qWait(100);
        QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR), "control-center-cores"_L1 + suffix));
        apptest::click(apptest::findByText(m_window, u"Total"_s));
        m_monitor->setActive(true);
    }
};

QTEST_MAIN(TestControlCenterPictures)
#include "tst_controlcenterpictures.moc"
