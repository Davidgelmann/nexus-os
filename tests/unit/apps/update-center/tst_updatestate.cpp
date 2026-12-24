#include "appupdates.h"
#include "systemstatus.h"
#include "systemupdates.h"

#include <QDateTime>
#include <QSignalSpy>
#include <QTest>

#include <optional>

using namespace Qt::StringLiterals;

namespace
{

struct Call {
    QString method;
    QVariantList arguments;
    int token = 0;
};

QVariantMap job(const QString &id, const QString &kind, double fraction = -1, bool cancellable = true)
{
    return {{u"id"_s, id},
            {u"kind"_s, kind},
            {u"fraction"_s, fraction},
            {u"stage"_s, u"downloading"_s},
            {u"cancellable"_s, cancellable}};
}

QVariantMap update(const QString &name, const QString &kind)
{
    return {{u"name"_s, name}, {u"version"_s, u"2.0"_s}, {u"summary"_s, u"Summary"_s}, {u"kind"_s, kind}};
}

const QVariantList TwoUpdates{update(u"openssl"_s, u"security"_s), update(u"nano"_s, u"normal"_s)};

/// The state with a service that only exists in this test.
template <typename State>
struct Fixture {
    State state;
    QVariantMap values;
    QList<Call> calls;

    Fixture()
    {
        QObject::connect(&state, &ServiceState::callRequested, &state,
                         [this](const QString &method, const QVariantList &arguments, int token) {
                             calls.append({method, arguments, token});
                         });
        state.setTimeouts(50, 50);
        values = {{u"Available"_s, true},       {u"Updates"_s, QVariantList()}, {u"Jobs"_s, QVariantList()},
                  {u"RebootRequired"_s, false}, {u"OfflinePrepared"_s, false},  {u"LastChecked"_s, now()}};
    }

    static qint64 now() { return QDateTime::currentSecsSinceEpoch(); }

    void start()
    {
        state.setValues(values);
        state.setReady(true);
    }
    void set(const QString &key, const QVariant &value)
    {
        values.insert(key, value);
        state.setValues(values);
    }
    /// Answers the last call.
    void answer(const QVariant &result) { state.reply(calls.last().token, result, {}, {}); }
    void refuse(const QString &name, const QString &message = u"why"_s)
    {
        state.reply(calls.last().token, {}, name, message);
    }
    void progress(const QString &id, double fraction)
    {
        state.signalReceived(u"JobProgress"_s, {id, fraction, u"installing"_s});
    }
    void finish(const QString &id, bool success = true, const QString &error = {})
    {
        state.signalReceived(u"JobFinished"_s, {id, success, error, success ? QString() : u"details"_s});
    }
    [[nodiscard]] QStringList methods() const
    {
        QStringList names;
        for (const Call &call : calls) {
            names.append(call.method);
        }
        return names;
    }
};

using System = Fixture<SystemUpdates>;
using Apps = Fixture<AppUpdates>;

constexpr auto Prefix = "io.github.davidgelmann.Nexus1.Error."_L1;

} // namespace

/// The states of system and application updates, without D-Bus or a window.
class TestUpdateState : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void restingStates()
    {
        System system;
        QCOMPARE(system.state.phase(), SystemUpdates::Connecting);
        QTRY_COMPARE(system.state.phase(), SystemUpdates::Unavailable);
        system.start();
        QCOMPARE(system.state.phase(), SystemUpdates::UpToDate);
        system.set(u"LastChecked"_s, 0);
        QCOMPARE(system.state.phase(), SystemUpdates::NotChecked);
        system.set(u"RebootRequired"_s, true);
        QCOMPARE(system.state.phase(), SystemUpdates::RestartRequired);
        system.set(u"Updates"_s, TwoUpdates);
        QCOMPARE(system.state.phase(), SystemUpdates::Available);
        system.set(u"OfflinePrepared"_s, true);
        QCOMPARE(system.state.phase(), SystemUpdates::Prepared);
        system.set(u"Available"_s, false);
        QCOMPARE(system.state.phase(), SystemUpdates::Unavailable);
    }

    void updatesAreGrouped()
    {
        System system;
        system.start();
        const QSignalSpy spy(&system.state, &SystemUpdates::updatesChanged);
        system.set(u"Updates"_s, QVariantList{update(u"zsh"_s, u"blocked"_s), update(u"vim"_s, u"surprise"_s),
                                              update(u"nano"_s, u"normal"_s), update(u"openssl"_s, u"security"_s),
                                              update({}, u"security"_s)});
        QCOMPARE(system.state.count(), 3);
        QCOMPARE(system.state.securityCount(), 1);
        const QVariantList groups = system.state.groups();
        QCOMPARE(groups.size(), 3);
        QCOMPARE(groups.at(0).toMap().value(u"kind"_s), u"security"_s);
        const QVariantList normal = groups.at(1).toMap().value(u"packages"_s).toList();
        QCOMPARE(normal.at(0).toMap().value(u"name"_s), u"nano"_s);
        QCOMPARE(normal.at(1).toMap().value(u"name"_s), u"vim"_s);
        QCOMPARE(groups.at(2).toMap().value(u"kind"_s), u"blocked"_s);
        // Other properties must not rebuild the list, which would close it.
        system.set(u"RebootRequired"_s, true);
        QCOMPARE(spy.count(), 1);
        // Only blocked updates: there is nothing to install.
        system.set(u"RebootRequired"_s, false);
        system.set(u"Updates"_s, QVariantList{update(u"zsh"_s, u"blocked"_s)});
        QCOMPARE(system.state.phase(), SystemUpdates::UpToDate);
    }

    void prepareRunsThroughItsStates()
    {
        System system;
        system.set(u"Updates"_s, TwoUpdates);
        system.start();
        const QSignalSpy succeeded(&system.state, &ServiceState::jobSucceeded);
        system.state.prepareOffline();
        QCOMPARE(system.methods(), QStringList{u"PrepareOffline"_s});
        QCOMPARE(system.state.phase(), SystemUpdates::Starting);
        system.answer(u"7"_s);
        QCOMPARE(system.state.phase(), SystemUpdates::Downloading);
        QCOMPARE(system.state.fraction(), -1.0);
        QVERIFY(!system.state.cancellable());
        system.set(u"Jobs"_s, QVariantList{job(u"7"_s, u"whatever"_s, 0.1)});
        QCOMPARE(system.state.phase(), SystemUpdates::Downloading);
        QVERIFY(system.state.cancellable());
        system.progress(u"7"_s, 0.5);
        // The old list again must not bring back 0.1.
        system.set(u"LastChecked"_s, 5);
        QCOMPARE(system.state.fraction(), 0.5);
        // While it runs, nothing else starts.
        system.state.installNow();
        system.state.check();
        QCOMPARE(system.calls.size(), 1);
        system.finish(u"7"_s);
        // The property still lists it for a moment.
        system.set(u"OfflinePrepared"_s, true);
        QCOMPARE(system.state.phase(), SystemUpdates::Prepared);
        system.set(u"Jobs"_s, QVariantList());
        QTest::qWait(80);
        QCOMPARE(system.state.phase(), SystemUpdates::Prepared);
        QCOMPARE(succeeded.count(), 1);
        QCOMPARE(succeeded.constFirst().constFirst(), u"prepare"_s);

        system.state.cancelOffline();
        QCOMPARE(system.calls.last().method, u"CancelOffline"_s);
        system.refuse(u"Failed"_s);
        QCOMPARE(system.state.problem(), u"cancel-offline"_s);
    }

    void signalsBeforeTheReply()
    {
        System system;
        system.set(u"Updates"_s, TwoUpdates);
        system.start();
        const QSignalSpy succeeded(&system.state, &ServiceState::jobSucceeded);
        system.state.installNow();
        system.progress(u"9"_s, 0.4);
        system.finish(u"9"_s, false, Prefix + "Failed"_L1);
        QCOMPARE(system.state.phase(), SystemUpdates::Starting);
        system.answer(u"9"_s);
        QCOMPARE(system.state.phase(), SystemUpdates::Failed);
        QCOMPARE(system.state.failedAction(), u"install"_s);
        QCOMPARE(system.state.failureName(), u"Failed"_s);
        QCOMPARE(system.state.failureMessage(), u"details"_s);

        system.state.retry();
        QCOMPARE(system.calls.last().method, u"Install"_s);
        QVERIFY(system.state.failedAction().isEmpty());
        system.finish(u"10"_s);
        system.answer(u"10"_s);
        QCOMPARE(system.state.phase(), SystemUpdates::Available);
        QCOMPARE(succeeded.count(), 1);
    }

    void someoneElsesJobEndsWhileWaiting()
    {
        System system;
        system.start();
        system.state.check();
        system.finish(u"other"_s, false, Prefix + "Failed"_L1);
        system.answer(u"mine"_s);
        QCOMPARE(system.state.phase(), SystemUpdates::Checking);
        system.finish(u"mine"_s);
        QCOMPARE(system.state.phase(), SystemUpdates::UpToDate);
    }

    void refusedCalls_data()
    {
        QTest::addColumn<QString>("error");
        QTest::newRow("not authorized") << u"NotAuthorized"_s;
        QTest::newRow("busy") << u"Busy"_s;
        QTest::newRow("no reply") << u"NoReply"_s;
    }

    void refusedCalls()
    {
        QFETCH(const QString, error);
        System system;
        system.set(u"Updates"_s, TwoUpdates);
        system.start();
        system.state.prepareOffline();
        system.refuse(error);
        QCOMPARE(system.state.phase(), SystemUpdates::Failed);
        QCOMPARE(system.state.failedAction(), u"prepare"_s);
        QCOMPARE(system.state.failureName(), error);
        QVERIFY(!system.state.busy());
        system.state.dismiss();
        QCOMPARE(system.state.phase(), SystemUpdates::Available);
    }

    void missingJobId()
    {
        System system;
        system.start();
        system.state.check();
        system.answer(QString());
        QCOMPARE(system.state.phase(), SystemUpdates::Failed);
    }

    void jobThatRunsAtStart()
    {
        System system;
        system.set(u"Jobs"_s, QVariantList{job(u"3"_s, u"install"_s, 0.6, false), QVariantMap()});
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"without an ID"_s));
        system.start();
        QCOMPARE(system.state.phase(), SystemUpdates::Installing);
        QCOMPARE(system.state.fraction(), 0.6);
        QVERIFY(!system.state.cancellable());
        system.finish(u"3"_s);
        QCOMPARE(system.state.phase(), SystemUpdates::UpToDate);
    }

    void jobKinds_data()
    {
        QTest::addColumn<QString>("kind");
        QTest::addColumn<SystemUpdates::Phase>("phase");
        QTest::newRow("check") << u"check"_s << SystemUpdates::Checking;
        QTest::newRow("prepare") << u"prepare-offline"_s << SystemUpdates::Downloading;
        QTest::newRow("install") << u"install"_s << SystemUpdates::Installing;
        QTest::newRow("unknown") << u"repair"_s << SystemUpdates::Working;
    }

    void jobKinds()
    {
        QFETCH(const QString, kind);
        QFETCH(const SystemUpdates::Phase, phase);
        System system;
        system.set(u"Jobs"_s, QVariantList{job(u"3"_s, kind)});
        system.start();
        QCOMPARE(system.state.phase(), phase);
    }

    void cancelling()
    {
        System system;
        system.set(u"Jobs"_s, QVariantList{job(u"3"_s, u"prepare"_s)});
        system.start();
        system.state.cancelJob();
        system.state.cancelJob();
        QCOMPARE(system.methods(), QStringList{u"CancelJob"_s});
        QCOMPARE(system.calls.last().arguments, QVariantList{u"3"_s});
        QVERIFY(system.state.cancelling());
        system.refuse(u"Failed"_s);
        QVERIFY(!system.state.cancelling());
        QCOMPARE(system.state.problem(), u"cancel-job"_s);
        system.state.cancelJob();
        system.finish(u"3"_s, false, Prefix + "Cancelled"_L1);
        QCOMPARE(system.state.phase(), SystemUpdates::UpToDate);
        QCOMPARE(system.state.cancelledAction(), u"prepare"_s);
        QVERIFY(system.state.failedAction().isEmpty());
    }

    void serviceVanishesAndReturns()
    {
        System system;
        system.set(u"Updates"_s, TwoUpdates);
        system.start();
        system.state.installNow();
        system.answer(u"1"_s);
        system.set(u"Jobs"_s, QVariantList{job(u"1"_s, u"install"_s)});
        system.state.setReady(false);
        QCOMPARE(system.state.phase(), SystemUpdates::Unavailable);
        QVERIFY(system.state.busy());
        // The same job still runs.
        system.state.setReady(true);
        QTest::qWait(80);
        QCOMPARE(system.state.phase(), SystemUpdates::Installing);
        // The service was started again and knows nothing of it.
        system.state.setReady(false);
        system.values.insert(u"Jobs"_s, QVariantList());
        system.start();
        QTRY_COMPARE(system.state.phase(), SystemUpdates::Failed);
        QCOMPARE(system.state.failureName(), u"Interrupted"_s);
        // The new service counts its jobs from the start.
        system.state.retry();
        system.answer(u"1"_s);
        QCOMPARE(system.state.phase(), SystemUpdates::Installing);
        system.finish(u"1"_s);
        QCOMPARE(system.state.phase(), SystemUpdates::Available);
    }

    void jobLeavesTheListBeforeItsResult()
    {
        System system;
        system.set(u"Jobs"_s, QVariantList{job(u"1"_s, u"check"_s)});
        system.start();
        system.set(u"Jobs"_s, QVariantList());
        QCOMPARE(system.state.phase(), SystemUpdates::Checking);
        system.finish(u"1"_s);
        QCOMPARE(system.state.phase(), SystemUpdates::UpToDate);
        QTest::qWait(80);
        QCOMPARE(system.state.phase(), SystemUpdates::UpToDate);
    }

    void upToDateNeedsACurrentCheck()
    {
        System system;
        system.start();
        QCOMPARE(system.state.phase(), SystemUpdates::UpToDate);
        // Dismissing a failure does not make it a result.
        system.state.check();
        system.refuse(u"Failed"_s);
        QCOMPARE(system.state.phase(), SystemUpdates::Failed);
        system.state.dismiss();
        QCOMPARE(system.state.phase(), SystemUpdates::Outdated);
        // Neither does stopping it.
        system.state.check();
        system.answer(u"1"_s);
        system.finish(u"1"_s, false, Prefix + "Cancelled"_L1);
        QCOMPARE(system.state.phase(), SystemUpdates::Outdated);
        system.state.check();
        system.answer(u"2"_s);
        system.finish(u"2"_s);
        QCOMPARE(system.state.phase(), SystemUpdates::UpToDate);

        system.set(u"LastChecked"_s, System::now() - 691200);
        QCOMPARE(system.state.phase(), SystemUpdates::Outdated);
        system.set(u"LastChecked"_s, System::now() + 172800);
        QCOMPARE(system.state.phase(), SystemUpdates::Outdated);
    }

    void successElsewhereEndsAFailure()
    {
        System system;
        system.start();
        system.state.check();
        system.refuse(u"Busy"_s);
        QCOMPARE(system.state.phase(), SystemUpdates::Failed);
        system.set(u"Jobs"_s, QVariantList{job(u"5"_s, u"check"_s)});
        system.finish(u"5"_s);
        QCOMPARE(system.state.phase(), SystemUpdates::UpToDate);
    }

    void serviceRenewsAPreparedUpdate()
    {
        System system;
        system.set(u"Updates"_s, TwoUpdates);
        system.set(u"OfflinePrepared"_s, true);
        system.start();
        QCOMPARE(system.state.phase(), SystemUpdates::Prepared);
        // New package lists have undone it, and the service starts a job itself.
        system.set(u"OfflinePrepared"_s, false);
        system.set(u"Jobs"_s, QVariantList{job(u"4"_s, u"prepare-offline"_s)});
        QCOMPARE(system.state.phase(), SystemUpdates::Downloading);
        system.finish(u"4"_s, false, Prefix + "Failed"_L1);
        QCOMPARE(system.state.phase(), SystemUpdates::Failed);
        QCOMPARE(system.state.failedAction(), u"prepare"_s);
    }

    void snapshotStates_data()
    {
        QTest::addColumn<QString>("pending");
        QTest::addColumn<QVariant>("booted");
        QTest::addColumn<bool>("blocked");
        QTest::newRow("normal") << QString() << QVariant(QString()) << false;
        QTest::newRow("property is missing") << QString() << QVariant() << false;
        QTest::newRow("started") << QString() << QVariant(u"20261223-231501"_s) << true;
        QTest::newRow("pending") << u"20261223-231501"_s << QVariant() << true;
    }

    void snapshotStates()
    {
        QFETCH(const QString, pending);
        QFETCH(const QVariant, booted);
        QFETCH(const bool, blocked);
        System system;
        system.set(u"Updates"_s, TwoUpdates);
        system.set(u"OfflinePrepared"_s, true);
        system.start();
        QVariantMap values{{u"Supported"_s, true},
                           {u"PendingRestore"_s, pending},
                           {u"Snapshots"_s, QVariantList{QVariantMap{{u"id"_s, u"20261223-231501"_s},
                                                                     {u"created"_s, 1782256501},
                                                                     {u"kind"_s, u"update"_s}}}}};
        if (booted.isValid()) {
            values.insert(u"BootedSnapshot"_s, booted);
        }
        system.state.setRecoveryValues(values);
        system.state.setRecoveryReady(true);
        QCOMPARE(system.state.installBlocked(), blocked);
        QCOMPARE(system.state.bootedSnapshot(), booted.toString());
        QCOMPARE(system.state.bootedSnapshotTime(), booted.toString().isEmpty() ? 0 : 1782256501);
        // A prepared update does not happen when the restart leaves this state.
        QCOMPARE(system.state.phase(), blocked ? SystemUpdates::Available : SystemUpdates::Prepared);
        system.set(u"OfflinePrepared"_s, false);
        system.state.installNow();
        system.state.prepareOffline();
        // The service makes the snapshot, so nothing else is called.
        QCOMPARE(system.methods(), blocked ? QStringList() : QStringList{u"Install"_s});
    }

    void automaticCheck_data()
    {
        QTest::addColumn<bool>("enabled");
        QTest::addColumn<int>("age");
        QTest::addColumn<bool>("prepared");
        QTest::addColumn<int>("checks");
        QTest::newRow("old") << true << 90000 << false << 1;
        QTest::newRow("recent") << true << 80000 << false << 0;
        QTest::newRow("off") << false << 90000 << false << 0;
        QTest::newRow("prepared") << true << 90000 << true << 0;
        QTest::newRow("clock was wrong") << true << -90000 << false << 1;
    }

    void automaticCheck()
    {
        QFETCH(const bool, enabled);
        QFETCH(const int, age);
        QFETCH(const bool, prepared);
        QFETCH(const int, checks);
        System system;
        system.state.setAutomaticCheck(enabled);
        system.set(u"LastChecked"_s, System::now() - age);
        system.set(u"OfflinePrepared"_s, prepared);
        const QSignalSpy started(&system.state, &SystemUpdates::checkStarted);
        system.start();
        QTest::qWait(20);
        QCOMPARE(system.calls.size(), checks);
        QCOMPARE(started.count(), checks);
        // Never a second time.
        system.set(u"RebootRequired"_s, true);
        QTest::qWait(20);
        QCOMPARE(system.calls.size(), checks);
    }

    void applications()
    {
        Apps apps;
        QCOMPARE(apps.state.phase(), AppUpdates::Connecting);
        apps.start();
        // The service starts with an empty list, which proves nothing.
        QCOMPARE(apps.state.phase(), AppUpdates::NotChecked);
        apps.state.refresh();
        apps.answer(u"r1"_s);
        apps.finish(u"r1"_s, false, Prefix + "Failed"_L1);
        QCOMPARE(apps.state.phase(), AppUpdates::Failed);
        apps.state.dismiss();
        QCOMPARE(apps.state.phase(), AppUpdates::NotChecked);
        apps.state.refresh();
        apps.answer(u"r2"_s);
        apps.finish(u"r2"_s);
        QCOMPARE(apps.state.phase(), AppUpdates::UpToDate);
        apps.state.setReady(false);
        apps.state.setReady(true);
        QCOMPARE(apps.state.phase(), AppUpdates::NotChecked);
        apps.set(u"Updates"_s,
                 QVariantList{QVariantMap{{u"ref"_s, u"app/a"_s}, {u"id"_s, u"a"_s}, {u"downloadBytes"_s, 1000}},
                              QVariantMap{{u"ref"_s, u"app/b"_s}, {u"name"_s, u"Bee"_s}, {u"downloadBytes"_s, 500}},
                              QVariantMap()});
        QCOMPARE(apps.state.phase(), AppUpdates::Available);
        QCOMPARE(apps.state.updates().size(), 2);
        QCOMPARE(apps.state.updates().at(0).toMap().value(u"name"_s), u"a"_s);
        QCOMPARE(apps.state.totalBytes(), 1500.0);

        apps.state.update({u"app/b"_s});
        QCOMPARE(apps.calls.last().method, u"Update"_s);
        QCOMPARE(apps.calls.last().arguments, QVariantList{QStringList{u"app/b"_s}});
        QCOMPARE(apps.state.phase(), AppUpdates::Updating);
        apps.answer(u"1"_s);
        apps.finish(u"1"_s, false, Prefix + "Failed"_L1);
        QCOMPARE(apps.state.phase(), AppUpdates::Failed);
        apps.state.retry();
        QCOMPARE(apps.calls.last().arguments, QVariantList{QStringList{u"app/b"_s}});
        apps.finish(u"2"_s);
        apps.answer(u"2"_s);

        // The Store installs something, and its failure is not ours.
        apps.set(u"Jobs"_s, QVariantList{job(u"5"_s, u"install"_s)});
        QCOMPARE(apps.state.phase(), AppUpdates::Working);
        apps.finish(u"5"_s, false, Prefix + "Failed"_L1);
        QCOMPARE(apps.state.phase(), AppUpdates::Available);
    }

    void systemFiles()
    {
        using Status = SystemStatus;
        QCOMPARE(Status::parseAptConfig("APT \"\";\nAPT::Periodic::Unattended-Upgrade \"1\";\n"), Status::On);
        QCOMPARE(Status::parseAptConfig("APT::Periodic::Unattended-Upgrade \"0\";\n"), Status::Off);
        QCOMPARE(Status::parseAptConfig("APT \"\";\n"), Status::Off);
        QCOMPARE(Status::parseAptConfig(""), Status::Unknown);
        const auto failed = Status::parseOfflineResult(
            "[PackageKit Offline Update Results]\nSuccess=false\nErrorCode=no-space\nErrorDetails=Disk\\nfull = bad\n");
        QVERIFY(failed.valid && !failed.success);
        QCOMPARE(failed.error, u"Disk full = bad"_s);
        QVERIFY(Status::parseOfflineResult("Success=true").success);
        QVERIFY(!Status::parseOfflineResult("\xff\x00nonsense").valid);
    }
};

QTEST_GUILESS_MAIN(TestUpdateState)
#include "tst_updatestate.moc"
