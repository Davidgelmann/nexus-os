#include "updatecenterfixture.h"

#include <QSettings>

/// Applications, messages, snapshots, history and options.
class TestUpdateCenterPages : public UpdateCenterFixture
{
    Q_OBJECT

private Q_SLOTS:
    void applications()
    {
        m_flatpak->set(u"Updates"_s, AppUpdateList);
        m_flatpak->answer(u"Update"_s, u"f1"_s);
        startServices();
        load();
        QTRY_VERIFY(text("appsText").startsWith(u"2 updates"_s));
        click("updateApps");
        QTRY_COMPARE(m_flatpak->calls(), QStringList{u"Update"_s});
        m_flatpak->set(u"Jobs"_s, QVariantList{job(u"f1"_s, u"update"_s, 0.3, u"downloading"_s, true)});
        QTRY_VERIFY(item(u"cancelApps"_s) != nullptr);
        picture(u"apps"_s);
        m_flatpak->finish(u"f1"_s, false, u"Failed"_s, u"No space left on device"_s);
        QTRY_VERIFY(text("appsText").startsWith(u"Not everything was updated"_s));
        QVERIFY(item(u"retryApps"_s) != nullptr);
        // The system part is not affected.
        QCOMPARE(title(), u"Your system is up to date"_s);
    }

    void failedApplicationCheck()
    {
        m_flatpak->set(u"Updates"_s, QVariantList());
        startServices();
        load();
        QTRY_VERIFY(text("appsText").startsWith(u"No updates are known"_s));
        m_flatpak->answer(u"Refresh"_s, u"r1"_s);
        click("refreshApps");
        QTRY_VERIFY(m_flatpak->calls().contains(u"Refresh"_s));
        QTRY_VERIFY(text("appsText").startsWith(u"Looking for"_s));
        // One source answered and another one did not.
        m_flatpak->set(u"Updates"_s, QVariantList{QVariantMap{{u"ref"_s, u"app/org.kde.kate/x86_64/stable"_s},
                                                              {u"id"_s, u"org.kde.kate"_s},
                                                              {u"name"_s, u"Kate"_s},
                                                              {u"downloadBytes"_s, 1000ULL}}});
        m_flatpak->finish(u"r1"_s, false, u"Failed"_s, u"example.org does not answer"_s);
        QTRY_VERIFY(item(u"retryApps"_s) != nullptr);
        m_flatpak->answer(u"Update"_s, u"u1"_s);
        click("updateApps");
        QTRY_VERIFY(m_flatpak->calls().contains(u"Update"_s));
        m_flatpak->set(u"Updates"_s, QVariantList());
        m_flatpak->finish(u"u1"_s);
        // The check still has not worked.
        QTRY_VERIFY(text("appsText").startsWith(u"No updates are known"_s));
    }

    void failedInstallationDuringRestart()
    {
        writeFile(u"offline"_s, "[PackageKit Offline Update Results]\nSuccess=false\nErrorDetails=The disk is full\n");
        m_recovery->set(u"PendingRestore"_s, u"1"_s);
        startServices();
        load();
        QTRY_VERIFY(item(u"offlineFailure"_s) != nullptr);
        QVERIFY(text("offlineFailure").contains(u"The disk is full"_s));
        QTRY_VERIFY(item(u"restorePending"_s) != nullptr);
        QTRY_VERIFY(item(u"restartToRestore"_s) != nullptr);
        picture(u"banners"_s);
        QVERIFY(QMetaObject::invokeMethod(item(u"offlineFailure"_s), "dismissed"));
        QTRY_VERIFY(item(u"offlineFailure"_s) == nullptr);
        m_engine.reset();
        load();
        QTRY_VERIFY(item(u"restorePending"_s) != nullptr);
        QVERIFY(item(u"offlineFailure"_s) == nullptr);
    }

    void startedSnapshot()
    {
        m_updates->set(u"Updates"_s, Updates);
        m_recovery->refuse(u"RestoreSnapshot"_s, u"NotAuthorized"_s);
        startServices();
        load();
        QTRY_VERIFY(item(u"prepare"_s) != nullptr);
        QVERIFY(item(u"bootedSnapshot"_s) == nullptr);
        m_recovery->set(u"BootedSnapshot"_s, u"1"_s);
        QTRY_VERIFY(item(u"bootedSnapshot"_s) != nullptr);
        QTRY_VERIFY(item(u"prepare"_s) == nullptr);
        QVERIFY(item(u"installNow"_s) == nullptr);
        picture(u"booted-snapshot"_s);

        click("restoreBooted");
        QTRY_VERIFY(object("restoreDialog")->property("open").toBool());
        picture(u"restore-dialog"_s, false);
        click("dialogCancel");
        QTRY_VERIFY(!object("restoreDialog")->property("open").toBool());
        QVERIFY(m_recovery->calls().isEmpty());

        click("restoreBooted");
        click("dialogConfirm");
        QTRY_VERIFY(text("problem").contains(u"nothing was restored"_s));
        QCOMPARE(m_recovery->calls(), QStringList{u"RestoreSnapshot"_s});
        m_recovery->accept(u"RestoreSnapshot"_s);
        click("restoreBooted");
        click("dialogConfirm");
        QTRY_COMPARE(m_recovery->calls().size(), 2);
        m_recovery->set(u"PendingRestore"_s, u"1"_s);
        QTRY_VERIFY(item(u"restorePending"_s) != nullptr);
        QVERIFY(item(u"bootedSnapshot"_s) == nullptr);
        QTRY_VERIFY(item(u"problem"_s) == nullptr);
        // And only a second question restarts the computer.
        click("restartToRestore");
        QTRY_VERIFY(object("restartDialog")->property("open").toBool());
        QVERIFY(object("restartDialog")->property("text").toString().contains(u"snapshot"_s));
        QVERIFY(m_power->calls().isEmpty());
        // A job that starts meanwhile takes the question away.
        m_updates->set(u"Jobs"_s, QVariantList{job(u"9"_s, u"install"_s, 0.1, u"installing"_s, false)});
        QTRY_VERIFY(!object("restartDialog")->property("open").toBool());
        QVERIFY(m_power->calls().isEmpty());
    }

    void failedCheckIsNotUpToDate()
    {
        m_updates->answer(u"Check"_s, u"c1"_s);
        m_flatpak->answer(u"Refresh"_s, u"r1"_s);
        startServices();
        load();
        QTRY_COMPARE(title(), u"Your system is up to date"_s);
        click("check");
        QTRY_COMPARE(title(), u"Checking for updates"_s);
        m_updates->finish(u"c1"_s, false, u"Failed"_s, u"Could not resolve 'archive.ubuntu.com'"_s);
        QTRY_COMPARE(title(), u"The check did not work"_s);
        click("dismissFailure");
        QTRY_COMPARE(title(), u"Check for new updates"_s);
        picture(u"outdated"_s, false);
    }

    void longPackageListGrowsInSteps()
    {
        QVariantList many;
        for (int i = 0; i < 300; ++i) {
            many.append(update(u"package-%1"_s.arg(i, 3, 10, QChar(u'0')), u"2.0"_s, u"Text"_s, u"normal"_s));
        }
        m_updates->set(u"Updates"_s, many);
        startServices();
        load();
        click("group-normal");
        QTRY_VERIFY(apptest::findByText(m_window, u"package-039"_s) != nullptr);
        QVERIFY(apptest::findByText(m_window, u"package-040"_s) == nullptr);
        QQuickItem *more = item(u"showMore"_s);
        QVERIFY(more != nullptr);
        QCOMPARE(more->property("text").toString(), u"Show more (260 left)"_s);
        QVERIFY(QMetaObject::invokeMethod(more, "click"));
        QTRY_VERIFY(apptest::findByText(m_window, u"package-239"_s) != nullptr);
        QVERIFY(apptest::findByText(m_window, u"package-240"_s) == nullptr);
    }

    void opensRecovery()
    {
        startServices();
        load();
        QTRY_VERIFY(item(u"openRecovery"_s) != nullptr);
        click("openRecovery");
        QFile started(m_files.filePath(u"started"_s));
        QTRY_VERIFY(started.size() > 0);
        QVERIFY(started.open(QIODevice::ReadOnly));
        QCOMPARE(started.readAll(), "--page recovery\n");
    }

    void historyPage()
    {
        startServices();
        load();
        showPage(u"history"_s);
        QQuickItem *list = item(u"historyList"_s);
        QVERIFY(list != nullptr);
        QTRY_COMPARE(list->property("count").toInt(), 4);
        QVERIFY(apptest::findByText(m_window, u"Today"_s) != nullptr);
        QVERIFY(apptest::findByText(m_window, u"Yesterday"_s) != nullptr);
        // By keyboard: from the search into the list, and open the first run.
        item(u"search"_s)->forceActiveFocus();
        QTest::keyClick(m_window, Qt::Key_Down);
        QTest::keyClick(m_window, Qt::Key_Return);
        QTRY_VERIFY(apptest::findByText(m_window, u"openssl"_s) != nullptr);
        picture(u"history"_s);
        QTest::keyClick(m_window, Qt::Key_Down);
        QCOMPARE(list->property("currentIndex").toInt(), 1);
        QTest::keyClick(m_window, Qt::Key_Up);
        QTest::keyClick(m_window, Qt::Key_Up);
        QVERIFY(item(u"search"_s)->hasActiveFocus());

        for (const char key : {'c', 'u', 'r', 'l'}) {
            QTest::keyClick(m_window, key);
        }
        QTRY_COMPARE(list->property("count").toInt(), 1);
        QTRY_VERIFY(apptest::findByText(m_window, u"libcurl4t64"_s) != nullptr);
        picture(u"history-search"_s, false);
        QTest::keyClick(m_window, 'x');
        QTRY_VERIFY(item(u"historyEmpty"_s) != nullptr);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_COMPARE(list->property("count").toInt(), 4);
    }

    void optionsPage()
    {
        writeFile(u"offline"_s, "[PackageKit Offline Update Results]\nSuccess=true\n");
        startServices();
        load();
        showPage(u"options"_s);
        QTRY_VERIFY(item(u"unattended"_s) != nullptr);
        QCOMPARE(text("offlineResult"), u"Worked"_s);
        picture(u"options"_s);
        click("automaticCheck");
        const QSettings settings(m_home.path() + "/config/nexus-os/update-center.conf"_L1, QSettings::IniFormat);
        QCOMPARE(settings.value("AutomaticCheck").toString(), u"false"_s);
    }
};

QTEST_MAIN(TestUpdateCenterPages)
#include "tst_updatecenterpages.moc"
