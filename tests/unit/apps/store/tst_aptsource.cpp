#include "aptsource.h"
#include "mockpackagekit.h"
#include "privatebus.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

namespace
{

Operation operationFor(Operation::Kind kind, const QString &package)
{
    Operation operation;
    operation.kind = kind;
    operation.entry.key = "org.example."_L1 + package;
    operation.entry.name = package;
    operation.entry.offers = {{.source = UbuntuSourceId, .handle = package, .version = {}}};
    return operation;
}

} // namespace

/// Uses the real PackageKit library with a pretended PackageKit service on a
/// bus of its own. The real service and apt are not part of this test.
class TestAptSource : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        m_bus = std::make_unique<PrivateBus>("DBUS_SYSTEM_BUS_ADDRESS");
        QVERIFY(!m_bus->address().isEmpty());
        qRegisterMetaType<Outcome>();
    }

    void isUnavailableWithoutService()
    {
        AptSource source;
        QTRY_COMPARE(source.state(), SourceBackend::Unavailable);
        QTRY_COMPARE(run(source, operationFor(Operation::Kind::Install, u"kate"_s)).error,
                     Outcome::Error::NotAvailable);
    }

    void readsInstalledPackages()
    {
        startService();
        AptSource source;
        QTRY_COMPARE(source.state(), SourceBackend::Ready);
        QCOMPARE(source.installed().size(), 3);
        QCOMPARE(source.installed().value(u"gwenview"_s).version, u"4:25.08.1"_s);
        QVERIFY(!source.installed().contains(u"kate"_s));
    }

    void tellsSizes()
    {
        startService();
        AptSource source;
        QTRY_COMPARE(source.state(), SourceBackend::Ready);
        QFuture<OfferDetails> kate = source.details(operationFor(Operation::Kind::Install, u"kate"_s).entry);
        QTRY_VERIFY(kate.isFinished());
        QCOMPARE(kate.result().downloadBytes, 9000000U);
        QCOMPARE(kate.result().installedBytes, 27000000U);
        QCOMPARE(kate.result().texts.version, u"4:25.08.1"_s);
        QFuture<OfferDetails> gwenview = source.details(operationFor(Operation::Kind::Install, u"gwenview"_s).entry);
        QTRY_VERIFY(gwenview.isFinished());
        QCOMPARE(gwenview.result().installedBytes, 21000000U);
    }

    void installs()
    {
        startService();
        AptSource source;
        QTRY_COMPARE(source.state(), SourceBackend::Ready);
        QSignalSpy progress(&source, &SourceBackend::progress);
        QCOMPARE(run(source, operationFor(Operation::Kind::Install, u"kate"_s)).error, Outcome::Error::None);
        QVERIFY(m_service->isInstalled(u"kate"_s));
        QCOMPARE(m_service->log(), QStringList({u"simulate install kate"_s, u"install kate"_s}));
        QVERIFY(progress.size() >= 3);
        QTRY_VERIFY(source.installed().contains(u"kate"_s));
    }

    void refusesToInstallWhatRemovesOthers()
    {
        startService();
        AptSource source;
        QTRY_COMPARE(source.state(), SourceBackend::Ready);
        const Outcome outcome = run(source, operationFor(Operation::Kind::Install, u"rival"_s));
        QCOMPARE(outcome.error, Outcome::Error::WouldRemove);
        QCOMPARE(outcome.packages, QStringList({u"gwenview"_s}));
        QCOMPARE(m_service->log(), QStringList({u"simulate install rival"_s}));
    }

    void explainsErrors_data()
    {
        QTest::addColumn<uint>("code");
        QTest::addColumn<int>("error");
        QTest::newRow("no permission") << uint(PackageKit::Transaction::ErrorNotAuthorized)
                                       << int(Outcome::Error::NotAuthorized);
        QTest::newRow("no network") << uint(PackageKit::Transaction::ErrorNoNetwork) << int(Outcome::Error::NoNetwork);
        QTest::newRow("no space") << uint(PackageKit::Transaction::ErrorNoSpaceOnDevice)
                                  << int(Outcome::Error::NoSpace);
        QTest::newRow("busy") << uint(PackageKit::Transaction::ErrorCannotGetLock) << int(Outcome::Error::Busy);
        QTest::newRow("other") << uint(PackageKit::Transaction::ErrorTransactionError) << int(Outcome::Error::Failed);
    }

    void explainsErrors()
    {
        QFETCH(const uint, code);
        QFETCH(const int, error);
        startService();
        AptSource source;
        QTRY_COMPARE(source.state(), SourceBackend::Ready);
        m_service->edit([code](MockPackages &state) { state.nextError = code; });
        QCOMPARE(int(run(source, operationFor(Operation::Kind::Install, u"kate"_s)).error), error);
        QVERIFY(!m_service->isInstalled(u"kate"_s));
    }

    void cancels()
    {
        startService();
        AptSource source;
        QTRY_COMPARE(source.state(), SourceBackend::Ready);
        m_service->edit([](MockPackages &state) { state.stepTime = 200; });
        QSignalSpy finished(&source, &SourceBackend::finished);
        source.start(1, operationFor(Operation::Kind::Install, u"kate"_s));
        QTRY_VERIFY(m_service->log().contains(u"install kate"_s));
        source.cancel(1);
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(finished.first().at(1).value<Outcome>().error, Outcome::Error::Cancelled);
        QVERIFY(!m_service->isInstalled(u"kate"_s));

        // During the questions before the real change.
        source.start(2, operationFor(Operation::Kind::Install, u"kate"_s));
        source.cancel(2);
        QTRY_COMPARE(finished.size(), 2);
        QCOMPARE(finished.last().at(1).value<Outcome>().error, Outcome::Error::Cancelled);
        QCOMPARE(m_service->log().count(u"install kate"_s), 1);
    }

    void plansAndRemoves()
    {
        startService();
        AptSource source;
        QTRY_COMPARE(source.state(), SourceBackend::Ready);
        Operation operation = operationFor(Operation::Kind::Remove, u"gwenview"_s);
        const RemovalPlan plan = this->plan(source, operation.entry);
        QCOMPARE(plan.outcome.error, Outcome::Error::None);
        QCOMPARE(plan.packages, QStringList({u"gwenview-plugins"_s}));
        QVERIFY(plan.essential.isEmpty());

        // Without agreement to the other package nothing happens.
        QCOMPARE(run(source, operation).error, Outcome::Error::WouldRemove);
        QVERIFY(m_service->isInstalled(u"gwenview"_s));
        QVERIFY(!m_service->log().contains(u"remove gwenview"_s));

        operation.confirmed = plan.packages;
        QCOMPARE(run(source, operation).error, Outcome::Error::None);
        QVERIFY(!m_service->isInstalled(u"gwenview"_s));
    }

    void removesDespiteWaitingUpdate()
    {
        startService();
        m_service->edit([](MockPackages &state) { state.newer.insert(u"gwenview-plugins"_s, u"2"_s); });
        AptSource source;
        QTRY_COMPARE(source.state(), SourceBackend::Ready);
        QCOMPARE(run(source, operationFor(Operation::Kind::Remove, u"gwenview-plugins"_s)).error, Outcome::Error::None);
        QVERIFY(!m_service->isInstalled(u"gwenview-plugins"_s));
    }

    void survivesServiceRestart()
    {
        startService();
        AptSource source;
        QTRY_COMPARE(source.state(), SourceBackend::Ready);
        m_service->edit([](MockPackages &state) { state.stepTime = 60000; });
        QSignalSpy finished(&source, &SourceBackend::finished);
        source.start(1, operationFor(Operation::Kind::Install, u"kate"_s));
        QTRY_VERIFY(m_service->log().contains(u"install kate"_s));
        m_service.reset();
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(finished.first().at(1).value<Outcome>().error != Outcome::Error::None);
        QTRY_COMPARE(source.state(), SourceBackend::Unavailable);
        startService();
        QTRY_COMPARE(source.state(), SourceBackend::Ready);
        QCOMPARE(run(source, operationFor(Operation::Kind::Install, u"kate"_s)).error, Outcome::Error::None);
        QCOMPARE(finished.size(), 2);
    }

    void neverRemovesTheDesktop()
    {
        startService();
        m_service->edit([](MockPackages &state) {
            state.removedWith.insert(u"gwenview"_s, {u"plasma-desktop"_s, u"nexus-shell"_s});
        });
        AptSource source;
        QTRY_COMPARE(source.state(), SourceBackend::Ready);
        Operation operation = operationFor(Operation::Kind::Remove, u"gwenview"_s);
        QCOMPARE(plan(source, operation.entry).essential, QStringList({u"nexus-shell"_s, u"plasma-desktop"_s}));
        // Not even with agreement.
        operation.confirmed = {u"plasma-desktop"_s, u"nexus-shell"_s};
        QCOMPARE(run(source, operation).error, Outcome::Error::Essential);
        QVERIFY(!m_service->log().contains(u"remove gwenview"_s));
    }

    void believesAptAboutEssentialPackages()
    {
        startService();
        AptSource source;
        QTRY_COMPARE(source.state(), SourceBackend::Ready);
        const auto refuse = [this] {
            m_service->edit([](MockPackages &state) {
                state.nextSimulationError = PackageKit::Transaction::ErrorCannotRemoveSystemPackage;
            });
        };
        const Operation operation = operationFor(Operation::Kind::Remove, u"gwenview"_s);
        refuse();
        const RemovalPlan plan = this->plan(source, operation.entry);
        QCOMPARE(plan.outcome.error, Outcome::Error::None);
        QCOMPARE(plan.essential, QStringList({u"gwenview"_s}));
        refuse();
        QCOMPARE(run(source, operation).error, Outcome::Error::Essential);
        QVERIFY(!m_service->log().contains(u"remove gwenview"_s));
    }

    void refreshes()
    {
        startService();
        AptSource source;
        QTRY_COMPARE(source.state(), SourceBackend::Ready);
        QCOMPARE(run(source, operationFor(Operation::Kind::Refresh, {})).error, Outcome::Error::None);
        QCOMPARE(m_service->log(), QStringList({u"refresh"_s}));
    }

    void cleanup() { m_service.reset(); }
    void cleanupTestCase() { m_bus.reset(); }

private:
    void startService()
    {
        MockPackages state;
        state.packages = {
            {u"kate"_s, {.version = u"4:25.08.1"_s, .installed = false, .size = 9000000}},
            {u"rival"_s, {.version = u"1"_s, .installed = false, .size = 10}},
            {u"gwenview"_s, {.version = u"4:25.08.1"_s, .installed = true, .size = 7000000}},
            {u"gwenview-plugins"_s, {.version = u"1"_s, .installed = true, .size = 10}},
            {u"systemd"_s, {.version = u"258"_s, .installed = true, .size = 10}},
        };
        state.removedWith.insert(u"gwenview"_s, {u"gwenview-plugins"_s});
        state.removedBy.insert(u"rival"_s, {u"gwenview"_s});
        m_service = std::make_unique<MockPackageKit>(m_bus->address(), state);
    }

    static Outcome run(AptSource &source, const Operation &operation)
    {
        static int job = 100;
        QSignalSpy finished(&source, &SourceBackend::finished);
        source.start(++job, operation);
        if (finished.isEmpty() && !finished.wait()) {
            return {.error = Outcome::Error::Failed, .details = u"The job did not end"_s, .packages = {}};
        }
        return finished.first().at(1).value<Outcome>();
    }

    static RemovalPlan plan(AptSource &source, const Entry &entry)
    {
        const QFuture<RemovalPlan> future = source.planRemoval(entry);
        return QTest::qWaitFor([&future] { return future.isFinished(); }) ? future.result() : RemovalPlan();
    }

    std::unique_ptr<PrivateBus> m_bus;
    std::unique_ptr<MockPackageKit> m_service;
};

QTEST_GUILESS_MAIN(TestAptSource)
#include "tst_aptsource.moc"
