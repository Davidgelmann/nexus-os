#include "aptsource.h"
#include "privatebus.h"

#include <QDBusConnectionInterface>
#include <QFile>
#include <QTest>

#include <unistd.h>

using namespace Qt::StringLiterals;

namespace
{

constexpr int patience = 20000;

Entry entryFor(const QString &package)
{
    Entry entry;
    entry.key = "org.example."_L1 + package;
    entry.name = package;
    entry.offers = {{.source = UbuntuSourceId, .handle = package, .version = {}}};
    return entry;
}

} // namespace

/// Asks the real PackageKit daemon and apt, on a bus of its own. Only questions
/// and simulations: nothing is installed, removed or downloaded. The daemon
/// needs root, so this runs in the development container only.
class TestRealPackageKit : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        const QString program = u"/usr/libexec/packagekitd"_s;
        const bool container = QFile::exists(u"/.dockerenv"_s) || QFile::exists(u"/run/.containerenv"_s);
        if (!container || geteuid() != 0 || !QFile::exists(program)) {
            QSKIP("Needs root in a container with packagekitd");
        }
        m_bus = std::make_unique<PrivateBus>("DBUS_SYSTEM_BUS_ADDRESS");
        QVERIFY(!m_bus->address().isEmpty());
        // Otherwise it clears the environment and looks for the real bus.
        m_daemon.start(program, {u"--keep-environment"_s});
        QVERIFY(m_daemon.waitForStarted());
        const auto running = [] {
            return QDBusConnection::systemBus()
                .interface()
                ->isServiceRegistered(u"org.freedesktop.PackageKit"_s)
                .value();
        };
        QTRY_VERIFY_WITH_TIMEOUT(running(), patience);
        m_source = std::make_unique<AptSource>();
        QTRY_COMPARE_WITH_TIMEOUT(m_source->state(), SourceBackend::Ready, patience);
    }

    void readsInstalledPackages()
    {
        QVERIFY(m_source->installed().size() > 100);
        QVERIFY(!m_source->installed().value(u"bash"_s).version.isEmpty());
        QVERIFY(!m_source->installed().contains(u"no-such-package"_s));
    }

    void tellsSizes()
    {
        const auto details = m_source->details(entryFor(u"bash"_s));
        QTRY_VERIFY_WITH_TIMEOUT(details.isFinished(), patience);
        QCOMPARE(details.result().texts.version, m_source->installed().value(u"bash"_s).version);
        QVERIFY(details.result().installedBytes > 500000);
    }

    void protectsTheSystem_data()
    {
        QTest::addColumn<QString>("package");
        QTest::addColumn<QString>("needed");
        QTest::addColumn<bool>("others");
        // apt refuses the first by itself.
        QTest::newRow("essential") << u"bash"_s << u"bash"_s << false;
        QTest::newRow("needed by others") << u"polkitd"_s << u"packagekit"_s << true;
    }

    void protectsTheSystem()
    {
        QFETCH(const QString, package);
        QFETCH(const QString, needed);
        QFETCH(const bool, others);
        const auto plan = m_source->planRemoval(entryFor(package));
        QTRY_VERIFY_WITH_TIMEOUT(plan.isFinished(), patience);
        QCOMPARE(plan.result().outcome.error, Outcome::Error::None);
        QVERIFY(plan.result().essential.contains(needed));
        QCOMPARE(plan.result().packages.contains(needed), others);
    }

    void cleanupTestCase()
    {
        m_source.reset();
        m_daemon.terminate();
        m_daemon.waitForFinished();
    }

private:
    std::unique_ptr<PrivateBus> m_bus;
    QProcess m_daemon;
    std::unique_ptr<AptSource> m_source;
};

QTEST_GUILESS_MAIN(TestRealPackageKit)
#include "tst_realpackagekit.moc"
