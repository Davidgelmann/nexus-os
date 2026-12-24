#include "apptest.h"
#include "mockservices.h"

#include <QDateTime>
#include <QProcess>
#include <QSettings>

using namespace Qt::StringLiterals;

namespace
{

constexpr auto Service = "io.github.davidgelmann.Nexus1"_L1;
constexpr auto RecoveryService = "io.github.davidgelmann.NexusRecovery1"_L1;

constexpr auto UpdateMethods = R"(
<method name="Check"><arg type="s" direction="out"/></method>
<method name="Install"><arg type="s" direction="out"/></method>
<method name="PrepareOffline"><arg type="s" direction="out"/></method>
<method name="CancelOffline"/>
<method name="CancelJob"><arg type="s" direction="in"/></method>)"_L1;
constexpr auto FlatpakMethods = R"(
<method name="Refresh"><arg type="s" direction="out"/></method>
<method name="Update"><arg type="as" direction="in"/><arg type="s" direction="out"/></method>
<method name="CancelJob"><arg type="s" direction="in"/></method>)"_L1;
constexpr auto RecoveryMethods = R"(
<method name="CreateSnapshot"><arg type="s" direction="in"/><arg type="s" direction="out"/></method>)"_L1;
constexpr auto PowerMethods = R"(<method name="Perform"><arg type="s" direction="in"/></method>)"_L1;

QVariantMap update(const QString &name, const QString &version, const QString &summary, const QString &kind)
{
    return {{u"id"_s, name},         {u"name"_s, name}, {u"version"_s, version}, {u"architecture"_s, u"amd64"_s},
            {u"summary"_s, summary}, {u"kind"_s, kind}};
}

QVariantMap job(const QString &id, const QString &kind, double fraction, const QString &stage, bool cancellable)
{
    return {{u"id"_s, id},
            {u"kind"_s, kind},
            {u"fraction"_s, fraction},
            {u"stage"_s, stage},
            {u"cancellable"_s, cancellable}};
}

const QVariantList Updates{
    update(u"openssl"_s, u"3.5.0-2ubuntu3"_s, u"Secure Sockets Layer toolkit - cryptographic utility"_s, u"security"_s),
    update(u"libssl3t64"_s, u"3.5.0-2ubuntu3"_s, u"Secure Sockets Layer toolkit - shared libraries"_s, u"security"_s),
    update(u"mesa-vulkan-drivers"_s, u"26.0.4-1ubuntu1~26.04.1"_s, u"Mesa Vulkan graphics drivers"_s, u"bugfix"_s),
    update(u"nano"_s, u"8.6-1"_s, u"small, friendly text editor inspired by Pico"_s, u"normal"_s),
    update(u"gjs"_s, u"1.86.0-1"_s, u"Mozilla-based javascript bindings"_s, u"blocked"_s),
};

const QVariantList AppUpdateList{
    QVariantMap{{u"ref"_s, u"app/org.gimp.GIMP/x86_64/stable"_s},
                {u"id"_s, u"org.gimp.GIMP"_s},
                {u"name"_s, u"GNU Image Manipulation Program"_s},
                {u"downloadBytes"_s, QVariant::fromValue<quint64>(84'300'000)}},
    QVariantMap{{u"ref"_s, u"app/org.videolan.VLC/x86_64/stable"_s},
                {u"id"_s, u"org.videolan.VLC"_s},
                {u"name"_s, u"VLC"_s},
                {u"downloadBytes"_s, QVariant::fromValue<quint64>(31'000'000)}},
};

constexpr auto Log = R"(
Start-Date: %3  06:12:44
Commandline: /usr/bin/unattended-upgrade
Upgrade: curl:amd64 (8.18.0-1ubuntu1, 8.18.0-1ubuntu2), libcurl4t64:amd64 (8.18.0-1ubuntu1, 8.18.0-1ubuntu2)
End-Date: %3  06:12:50

Start-Date: %2  19:41:10
Commandline: apt install htop
Install: htop:amd64 (3.4.1-5), libnl-3-200:amd64 (3.11.0-2, automatic)
End-Date: %2  19:41:15

Start-Date: %1  08:02:00
Commandline: apt remove nano
Remove: nano:amd64 (8.4-1)
Error: Sub-process /usr/bin/dpkg returned an error code (1)
End-Date: %1  08:02:03

Start-Date: %1  09:15:02
Commandline: packagekit role='update-packages'
Upgrade: openssl:amd64 (3.5.0-1, 3.5.0-2), libssl3t64:amd64 (3.5.0-1, 3.5.0-2)
Install: linux-image-7.0.0-12-generic:amd64 (7.0.0-12.12, automatic)
End-Date: %1  09:16:40
)"_L1;

} // namespace

/// The real window with services on a private bus.
class TestUpdateCenterWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        m_daemon.start(u"dbus-daemon"_s, {u"--session"_s, u"--print-address"_s, u"--nofork"_s});
        QVERIFY(m_daemon.waitForReadyRead());
        const QByteArray address = m_daemon.readLine().trimmed();
        QVERIFY(!address.isEmpty());
        qputenv("DBUS_SESSION_BUS_ADDRESS", address);
        qputenv("DBUS_SYSTEM_BUS_ADDRESS", address);
        QVERIFY(QDBusConnection::connectToBus(QString::fromLatin1(address), u"mock"_s).isConnected());
        QVERIFY(QDBusConnection::sessionBus().isConnected());
        QVERIFY(QDBusConnection::systemBus().isConnected());

        QVERIFY(QDir(m_files.path()).mkpath(u"bin"_s));
        const QDate today = QDate::currentDate();
        writeFile(u"history.log"_s, QString(Log)
                                        .arg(today.toString(Qt::ISODate), today.addDays(-1).toString(Qt::ISODate),
                                             today.addDays(-9).toString(Qt::ISODate))
                                        .toUtf8());
        writeFile(u"bin/nexus-control-center"_s,
                  "#!/bin/sh\necho \"$@\" > \"" + m_files.filePath(u"started"_s).toUtf8() + "\"\n");
        QVERIFY(QFile::setPermissions(m_files.filePath(u"bin/nexus-control-center"_s),
                                      QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        qputenv("PATH", m_files.filePath(u"bin"_s).toUtf8() + ':' + qgetenv("PATH"));
    }

    void init()
    {
        QFile::remove(m_home.path() + "/config/nexus-os/update-center.conf"_L1);
        QFile::remove(m_files.filePath(u"offline"_s));
        const QDBusConnection session = mockBus();
        m_updates = std::make_unique<MockService>(session, Service + ".Updates"_L1, UpdateMethods);
        m_flatpak = std::make_unique<MockService>(session, Service + ".Flatpak"_L1, FlatpakMethods);
        m_power = std::make_unique<MockService>(session, Service + ".Power"_L1, PowerMethods);
        m_recovery = std::make_unique<MockService>(mockBus(), RecoveryService, RecoveryMethods);
        m_updates->set(u"Available"_s, true);
        m_updates->set(u"Updates"_s, QVariantList());
        m_updates->set(u"LastChecked"_s, now() - 300);
        m_updates->set(u"RebootRequired"_s, false);
        m_updates->set(u"OfflinePrepared"_s, false);
        m_updates->set(u"Jobs"_s, QVariantList());
        m_flatpak->set(u"Available"_s, true);
        m_flatpak->set(u"Updates"_s, QVariantList());
        m_flatpak->set(u"Jobs"_s, QVariantList());
        m_power->set(u"Available"_s, true);
        m_power->set(u"Actions"_s, QStringList{u"suspend"_s, u"reboot"_s, u"power-off"_s});
        m_recovery->set(u"Supported"_s, true);
        m_recovery->set(u"UnsupportedReason"_s, QString());
        m_recovery->set(u"PendingRestore"_s, QString());
        m_recovery->set(u"Snapshots"_s, QVariantList{QVariantMap{{u"id"_s, u"1"_s},
                                                                 {u"created"_s, now() - 3 * 86400},
                                                                 {u"kind"_s, u"update"_s},
                                                                 {u"description"_s, u"Before updates"_s}}});
    }

    void cleanup()
    {
        m_engine.reset();
        m_window = nullptr;
        stopServices();
        m_updates.reset();
        m_flatpak.reset();
        m_power.reset();
        m_recovery.reset();
    }

    void cleanupTestCase()
    {
        m_daemon.terminate();
        m_daemon.waitForFinished();
    }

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
        m_updates->set(u"LastChecked"_s, now() - 2 * 86400);
        m_updates->answer(u"Check"_s, u"c1"_s);
        startServices();
        load();
        QTRY_COMPARE(title(), u"Checking for updates"_s);
        QCOMPARE(m_updates->calls(), QStringList{u"Check"_s});
    }

    void prepareWithSnapshot()
    {
        m_updates->set(u"Updates"_s, Updates);
        m_updates->answer(u"PrepareOffline"_s, u"p1"_s);
        m_flatpak->set(u"Updates"_s, AppUpdateList);
        m_recovery->answer(u"CreateSnapshot"_s, u"2"_s);
        m_recovery->hold(u"CreateSnapshot"_s);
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
        QTRY_COMPARE(title(), u"Creating a snapshot"_s);
        QTRY_COMPARE(m_recovery->calls(), QStringList{u"CreateSnapshot"_s});
        QVERIFY(m_updates->calls().isEmpty());
        picture(u"snapshot"_s, false);
        // Closing now would leave out the installation, so it asks.
        QVERIFY(!m_window->close());
        QTRY_VERIFY(object("leaveDialog")->property("open").toBool());
        m_recovery->release(u"CreateSnapshot"_s);
        QTRY_COMPARE(title(), u"Downloading updates"_s);
        QCOMPARE(m_recovery->calls(), QStringList{u"CreateSnapshot"_s});
        QVERIFY(!object("leaveDialog")->property("open").toBool());
        QCOMPARE(m_updates->calls(), QStringList{u"PrepareOffline"_s});

        m_updates->set(u"Jobs"_s, QVariantList{job(u"p1"_s, u"prepare"_s, 0.1, u"downloading"_s, true)});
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
        toggle("snapshotSwitch");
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
        QVERIFY(item(u"snapshotSwitch"_s) == nullptr);
        click("prepare");
        QTRY_COMPARE(title(), u"The download did not work"_s);
        QTRY_VERIFY(text("statusText").contains(u"Permission was not given"_s));

        m_updates->refuse(u"PrepareOffline"_s, u"Busy"_s, u"The package database is locked by apt (process 4711)."_s);
        click("retry");
        QTRY_VERIFY(text("statusText").contains(u"Another program is installing"_s));
        QTRY_VERIFY(text("failureDetails").contains(u"4711"_s));
        picture(u"failed"_s);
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

    void failedInstallationDuringRestart()
    {
        writeFile(u"offline"_s, "[PackageKit Offline Update Results]\nSuccess=false\nErrorDetails=The disk is full\n");
        m_recovery->set(u"PendingRestore"_s, u"1"_s);
        startServices();
        load();
        QTRY_VERIFY(item(u"offlineFailure"_s) != nullptr);
        QVERIFY(text("offlineFailure").contains(u"The disk is full"_s));
        QTRY_VERIFY(item(u"restorePending"_s) != nullptr);
        picture(u"banners"_s);
        QVERIFY(QMetaObject::invokeMethod(item(u"offlineFailure"_s), "dismissed"));
        QTRY_VERIFY(item(u"offlineFailure"_s) == nullptr);
        m_engine.reset();
        load();
        QTRY_VERIFY(item(u"restorePending"_s) != nullptr);
        QVERIFY(item(u"offlineFailure"_s) == nullptr);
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
        toggle("automaticCheck");
        const QSettings settings(m_home.path() + "/config/nexus-os/update-center.conf"_L1, QSettings::IniFormat);
        QCOMPARE(settings.value("AutomaticCheck").toString(), u"false"_s);
    }

private:
    static qint64 now() { return QDateTime::currentSecsSinceEpoch(); }

    void writeFile(const QString &name, const QByteArray &data)
    {
        QFile file(m_files.filePath(name));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(data);
    }

    static QDBusConnection mockBus() { return QDBusConnection(u"mock"_s); }

    static void startServices()
    {
        QVERIFY(mockBus().registerService(Service));
        QVERIFY(mockBus().registerService(RecoveryService));
    }

    static void stopServices()
    {
        mockBus().unregisterService(Service);
        mockBus().unregisterService(RecoveryService);
    }

    void load()
    {
        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_engine->setInitialProperties(
            {{u"logDirectory"_s, m_files.path()}, {u"offlineResultFile"_s, m_files.filePath(u"offline"_s)}});
        m_window = apptest::loadWindow(*m_engine, "Nexus.UpdateCenter");
        QVERIFY(m_window != nullptr);
    }

    void showPage(const QString &page)
    {
        m_window->setProperty("currentPage", page);
        QTRY_VERIFY(item(u"pages"_s)->property("settled").toBool());
    }

    [[nodiscard]] QQuickItem *item(const QString &name) const
    {
        return m_window != nullptr ? apptest::findByName(m_window, name) : nullptr;
    }
    [[nodiscard]] QObject *object(const char *name) const { return m_window->findChild<QObject *>(name); }
    [[nodiscard]] QString text(const char *name) const
    {
        const QQuickItem *found = item(QString::fromLatin1(name));
        return found != nullptr ? found->property("text").toString() : QString();
    }
    [[nodiscard]] double progress() const
    {
        const QQuickItem *bar = item(u"progress"_s);
        return bar != nullptr ? bar->property("value").toDouble() : -1;
    }
    [[nodiscard]] QString title() const { return text("statusTitle"); }

    /// Clicks once the button is there and has stopped moving.
    void click(const char *name)
    {
        const QString id = QString::fromLatin1(name);
        QTRY_VERIFY2(item(id) != nullptr && item(id)->isEnabled(), name);
        QTest::qWait(500);
        QQuickItem *found = item(id);
        QVERIFY2(found != nullptr, name);
        const QRectF place = found->mapRectToScene(found->boundingRect());
        if (!QRectF(0, 0, m_window->width(), m_window->height()).contains(place.center())) {
            // Below the edge of the window.
            found->forceActiveFocus(Qt::TabFocusReason);
            QTest::qWait(50);
        }
        apptest::click(found);
    }

    void toggle(const char *name) { click(name); }

    /// Light, dark and narrow, once animations are over.
    void picture(const QString &name, bool all = true)
    {
        auto *theme = m_engine->singletonInstance<QObject *>("Nexus.UI", "Theme");
        QVERIFY(theme != nullptr);
        QTest::qWait(600);
        // The other versions do not have to wait for animations.
        const QVariant motion = theme->property("reducedMotion");
        theme->setProperty("reducedMotion", true);
        const auto save = [&](const QString &suffix) {
            QTest::qWait(60);
            QVERIFY(
                apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR), u"update-center-"_s + name + suffix));
        };
        save({});
        if (!all) {
            theme->setProperty("reducedMotion", motion);
            return;
        }
        const QVariant mode = theme->property("mode");
        theme->setProperty("mode", 2);
        save(u"-dark"_s);
        const QSize size = m_window->size();
        m_window->resize(480, 860);
        save(u"-narrow-dark"_s);
        theme->setProperty("mode", 1);
        save(u"-narrow"_s);
        theme->setProperty("mode", mode);
        m_window->resize(size);
        theme->setProperty("reducedMotion", motion);
        QTest::qWait(50);
    }

    const apptest::TemporaryHome m_home;
    const QTemporaryDir m_files;
    QProcess m_daemon;
    std::unique_ptr<MockService> m_updates;
    std::unique_ptr<MockService> m_flatpak;
    std::unique_ptr<MockService> m_power;
    std::unique_ptr<MockService> m_recovery;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QQuickWindow *m_window = nullptr;
};

QTEST_MAIN(TestUpdateCenterWindow)
#include "tst_updatecenterwindow.moc"
