#include "updatecenterfixture.h"

/// The states of the system updates, and what the buttons call.
class TestUpdateCenterWindow : public UpdateCenterFixture
{
    Q_OBJECT

private Q_SLOTS:
    void withoutServices()
    {
        load();
        QTRY_COMPARE_WITH_TIMEOUT(title(), u"Updates are not available"_s, 8000);
        for (const char *name : {"check", "prepare", "installNow", "restart", "updateApps", "refreshApps"}) {
            QVERIFY2(item(QString::fromLatin1(name)) == nullptr, name);
        }
        QVERIFY(text("recoveryText").contains(u"cannot be undone automatically"_s));
        QVERIFY(text("appsText").contains(u"not running"_s));
        picture(u"unavailable"_s);
        // The service comes later.
        startServices();
        QTRY_COMPARE(title(), u"Your system is up to date"_s);
        QTRY_VERIFY(item(u"check"_s) != nullptr);
    }

    void packageKitIsMissing()
    {
        m_updates->set(u"Available"_s, false);
        startServices();
        load();
        QTRY_VERIFY(text("statusText").contains(u"PackageKit"_s));
        QVERIFY(item(u"check"_s) == nullptr);
    }

    void upToDateAndCheck()
    {
        m_updates->answer(u"Check"_s, u"c1"_s);
        m_flatpak->answer(u"Refresh"_s, u"r1"_s);
        startServices();
        load();
        setMotion(true);
        QTRY_COMPARE(title(), u"Your system is up to date"_s);
        QTRY_COMPARE(text("statusText"), u"Last checked 5 minutes ago."_s);
        picture(u"uptodate"_s);

        click("check");
        QTRY_COMPARE(title(), u"Checking for updates"_s);
        QTRY_COMPARE(m_updates->calls(), QStringList{u"Check"_s});
        QTRY_COMPARE(m_flatpak->calls(), QStringList{u"Refresh"_s});
        m_updates->progress(u"c1"_s, 0.35, u"refreshing"_s);
        QTRY_COMPARE(text("stage"), u"Reading package lists"_s);
        picture(u"checking"_s);
        m_updates->set(u"Updates"_s, Updates);
        m_updates->set(u"LastChecked"_s, now());
        m_updates->finish(u"c1"_s);
        m_flatpak->finish(u"r1"_s);
        QTRY_COMPARE(title(), u"4 updates available"_s);
        QTRY_VERIFY(text("statusText").startsWith(u"2 of them are security updates. Last checked just now"_s));
    }

    void automaticCheckAtStart()
    {
        m_flatpak->answer(u"Refresh"_s, u"r1"_s);
        m_updates->set(u"LastChecked"_s, now() - 172800);
        m_updates->answer(u"Check"_s, u"c1"_s);
        startServices();
        load();
        QTRY_COMPARE(title(), u"Checking for updates"_s);
        QTRY_COMPARE(m_updates->calls(), QStringList{u"Check"_s});
    }

    void prepare()
    {
        m_updates->set(u"Updates"_s, Updates);
        m_updates->answer(u"PrepareOffline"_s, u"p1"_s);
        m_flatpak->set(u"Updates"_s, AppUpdateList);
        startServices();
        load();
        QTRY_COMPARE(title(), u"4 updates available"_s);
        picture(u"available"_s);
        click("group-security");
        QTRY_VERIFY(apptest::findByText(m_window, u"openssl"_s) != nullptr);
        QTRY_VERIFY(apptest::findByText(m_window, u"3.5.0-2ubuntu3"_s) != nullptr);
        picture(u"packages"_s);
        click("group-security");

        click("prepare");
        QTRY_COMPARE(title(), u"Downloading updates"_s);
        // The service makes the snapshot. A second one would never be removed.
        QVERIFY(m_recovery->calls().isEmpty());
        QCOMPARE(m_updates->calls(), QStringList{u"PrepareOffline"_s});

        m_updates->set(u"Jobs"_s, QVariantList{job(u"p1"_s, u"prepare-offline"_s, 0.1, u"downloading"_s, true)});
        m_updates->progress(u"p1"_s, 0.62, u"downloading"_s);
        QTRY_COMPARE(progress(), 0.62);
        QTRY_VERIFY(item(u"cancel"_s) != nullptr);
        QTRY_VERIFY(text("statusText").contains(u"in the background"_s));
        picture(u"downloading"_s);

        m_updates->set(u"Jobs"_s, QVariantList());
        m_updates->set(u"OfflinePrepared"_s, true);
        m_updates->finish(u"p1"_s);
        QTRY_COMPARE(title(), u"Ready to install"_s);
        picture(u"prepared"_s);

        click("restart");
        QTRY_VERIFY(object("restartDialog")->property("open").toBool());
        picture(u"restart-dialog"_s);
        QVERIFY(m_power->calls().isEmpty());
        click("dialogConfirm");
        QTRY_COMPARE(m_power->calls(), QStringList{u"Perform"_s});
        click("cancelOffline");
        QTRY_COMPARE(m_updates->calls().last(), u"CancelOffline"_s);
        // While a job runs, the window closes without a question.
        QVERIFY(m_window->close());
    }

    void installNowWithEarlySignals()
    {
        m_updates->set(u"Updates"_s, Updates);
        m_updates->answer(u"Install"_s, u"i1"_s);
        m_updates->beforeReply(u"Install"_s, [this] {
            m_updates->progress(u"i1"_s, 1, u"finished"_s);
            m_updates->set(u"Updates"_s, QVariantList());
            m_updates->set(u"RebootRequired"_s, true);
            m_updates->finish(u"i1"_s);
        });
        startServices();
        load();
        QTRY_COMPARE(title(), u"4 updates available"_s);
        click("installNow");
        QTRY_VERIFY(object("installDialog")->property("open").toBool());
        QVERIFY(m_updates->calls().isEmpty());
        click("dialogConfirm");
        QTRY_COMPARE(title(), u"Restart to finish"_s);
        QCOMPARE(m_updates->calls(), QStringList{u"Install"_s});
        QVERIFY(m_recovery->calls().isEmpty());
        picture(u"restart"_s);
        // Without the permission to restart there is no button for it.
        m_power->set(u"Actions"_s, QStringList{u"suspend"_s});
        QTRY_VERIFY(item(u"restart"_s) == nullptr);
    }

    void failures()
    {
        m_updates->set(u"Updates"_s, Updates);
        m_recovery->set(u"Supported"_s, false);
        m_recovery->set(u"UnsupportedReason"_s, u"The system is not on a Btrfs file system."_s);
        m_updates->refuse(u"PrepareOffline"_s, u"NotAuthorized"_s);
        startServices();
        load();
        QTRY_COMPARE(title(), u"4 updates available"_s);
        QVERIFY(text("recoveryText").contains(u"Btrfs"_s));
        click("prepare");
        QTRY_COMPARE(title(), u"The download did not work"_s);
        QTRY_VERIFY(text("statusText").contains(u"Permission was not given"_s));

        m_updates->refuse(u"PrepareOffline"_s, u"Busy"_s, u"The package database is locked by apt (process 4711)."_s);
        click("retry");
        QTRY_VERIFY(text("statusText").contains(u"Another program is installing"_s));
        QVERIFY(item(u"failureDetails"_s) == nullptr);
        picture(u"failed"_s);
        click("failureDetailsButton");
        QTRY_VERIFY(item(u"failureDetails"_s) != nullptr);
        QVERIFY(text("failureDetails").contains(u"4711"_s));
        picture(u"failed-details"_s);
        click("dismissFailure");
        QTRY_COMPARE(title(), u"4 updates available"_s);
    }

    void jobRunsAtStartAndServiceVanishes()
    {
        m_updates->set(u"Updates"_s, Updates);
        m_updates->set(u"Jobs"_s, QVariantList{job(u"x"_s, u"install"_s, 0.4, u"installing"_s, false)});
        startServices();
        load();
        QTRY_COMPARE(title(), u"Installing updates"_s);
        QTRY_COMPARE(progress(), 0.4);
        QVERIFY(item(u"cancel"_s) == nullptr);
        picture(u"installing"_s);
        stopServices();
        QTRY_COMPARE(title(), u"The update service stopped"_s);
        m_updates->set(u"Jobs"_s, QVariantList());
        startServices();
        QTRY_COMPARE_WITH_TIMEOUT(title(), u"The installation did not finish"_s, 8000);
    }
};

QTEST_MAIN(TestUpdateCenterWindow)
#include "tst_updatecenterwindow.moc"
