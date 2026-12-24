#include "controlcentertest.h"
#include "processmodel.h"

#include <QProcess>
#include <QQmlPropertyMap>
#include <QSignalSpy>

/// What the pages do.
class TestControlCenterWindow : public ControlCenterTest
{
    Q_OBJECT

private Q_SLOTS:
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
        startServices();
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
        apptest::click(apptest::findByText(m_window, u"Look for drivers"_s));
        QCOMPARE(m_window->property("currentPage").toString(), u"hardware"_s);
    }

    void opensUpdateCenter()
    {
        open("overview");
        // Nobody asked for it yet.
        QVERIFY(item("launchProblem") == nullptr);
        // It is not installed in the test's home.
        press("openUpdateCenter");
        QCOMPARE(text("launchProblem"), u"The Update Center is not installed."_s);
        open("performance");
        open("overview");
        QVERIFY(item("launchProblem") == nullptr);

        // The real desktop file, but no program for it.
        const QString applications = m_home.path() + "/data/applications/"_L1;
        QVERIFY(QDir().mkpath(applications));
        const QString source = QStringLiteral(UPDATE_CENTER_DESKTOP_FILE);
        QVERIFY(QFile::copy(source, applications + QFileInfo(source).fileName()));
        // The list of programs is looked at again only after a moment.
        QTRY_VERIFY((apptest::click(item("openUpdateCenter")),
                     text("launchProblem") != u"The Update Center is not installed."_s));
        QTRY_VERIFY(text("launchProblem").contains(u"nexus-update-center"_s));

        const QString program = m_home.path() + "/bin/nexus-update-center"_L1;
        const QString started = m_home.path() + "/started"_L1;
        QVERIFY(writeFixture(m_home.path(), u"bin/nexus-update-center"_s,
                             "#!/bin/sh\n: > '" + QFile::encodeName(started) + "'\n"));
        QVERIFY(QFile::setPermissions(program, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        qputenv("PATH", QFile::encodeName(m_home.path() + "/bin:"_L1) + qgetenv("PATH"));
        press("openUpdateCenter");
        QTRY_VERIFY(QFile::exists(started));
        QVERIFY(item("launchProblem") == nullptr);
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
        // The service accepts nothing else until the restart.
        QTRY_VERIFY(enabled("cancelRestore"));
        QVERIFY(!enabled("restore-s2"));
        QVERIFY(!enabled("createSnapshot"));
        QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR), u"control-center-recovery-pending"_s));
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
        onMock(&m_recovery, [this] { m_recovery.setSupported(true, {}); });
    }

    void showsStartedSnapshot()
    {
        open("recovery");
        QTRY_VERIFY(enabled("createSnapshot"));
        QVERIFY(item("bootedCard") == nullptr);
        // The client drops properties that its copy of the contract lacks, and
        // this one is new. So it is entered by hand before the service returns.
        const QString name = u"io.github.davidgelmann.NexusRecovery1"_s;
        QVERIFY(m_nexus.unregisterService(name));
        QTRY_VERIFY(item("createSnapshot") == nullptr);
        auto *service = m_window->property("recoveryService").value<QObject *>();
        QVERIFY(service != nullptr);
        auto *values = qobject_cast<QQmlPropertyMap *>(service->property("values").value<QObject *>());
        QVERIFY(values != nullptr);
        values->insert(u"BootedSnapshot"_s, u"s1"_s);
        onMock(&m_recovery, [this] { m_recovery.booted = u"s1"_s; });
        QVERIFY(m_nexus.registerService(name));

        QTRY_VERIFY(item("bootedCard") != nullptr);
        QVERIFY(text("bootedText").contains(u"Fresh installation"_s));
        QVERIFY(!enabled("createSnapshot"));
        QVERIFY(!enabled("delete-s1"));
        QVERIFY(enabled("delete-s2"));
        QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR), u"control-center-recovery-booted"_s));
        press("restoreBooted");
        QTRY_VERIFY(item("dialogConfirm") != nullptr);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(item("dialogConfirm") == nullptr);
        QVERIFY(item("pendingCard") == nullptr);
        press("restoreBooted");
        confirm();
        QTRY_VERIFY(item("pendingCard") != nullptr);
        QVERIFY(item("restoreBooted") == nullptr);
        open("overview");
        QVERIFY(apptest::findByText(m_window, u"This is a snapshot"_s) != nullptr);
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

    void warnsBeforeEndingTheSession()
    {
        QProcess child;
        const QString program = m_home.path() + "/ksmserver"_L1;
        QVERIFY(QFile::copy(QStandardPaths::findExecutable(u"bash"_s), program));
        child.start(program, {u"-c"_s, u"read line"_s});
        QVERIFY2(child.waitForStarted(), qPrintable(child.errorString()));
        open("processes");
        auto *model = m_window->findChild<ProcessModel *>(u"processModel"_s);
        item("processSearch")->setProperty("text", QString::number(child.processId()));
        QTRY_COMPARE(model->rowCount(), 1);
        model->select(0);
        press("endButton");
        QTRY_VERIFY(item("dialogConfirm") != nullptr);
        QVERIFY(m_window->findChild<QObject *>(u"endDialog"_s)->property("text").toString().contains(u"session"_s));
        QTRY_COMPARE(m_window->findChild<QQuickItem *>(u"endDialog"_s)->opacity(), 1.0);
        QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR), u"control-center-end-session"_s));
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(item("dialogConfirm") == nullptr);
        QCOMPARE(child.state(), QProcess::Running);
        child.kill();
        QVERIFY(child.waitForFinished());
        item("processSearch")->setProperty("text", QString());
    }

    void drawsNothingWithoutNeed()
    {
        // The overview is hidden and still gets new values. Its bars must not
        // keep the window drawing.
        open("storage");
        QTest::qWait(500);
        QSignalSpy samples(m_monitor, &SystemMonitor::sampled);
        QSignalSpy frames(m_window, &QQuickWindow::frameSwapped);
        QTRY_VERIFY(samples.count() >= 3);
        QVERIFY2(frames.count() <= 6, qPrintable(QString::number(frames.count())));
    }

    void stopsMeasuringWhenHidden()
    {
        m_window->hide();
        QTRY_VERIFY(!m_monitor->isActive());
        m_window->show();
        QTRY_VERIFY(m_monitor->isActive());
    }
};

QTEST_MAIN(TestControlCenterWindow)
#include "tst_controlcenterwindow.moc"
