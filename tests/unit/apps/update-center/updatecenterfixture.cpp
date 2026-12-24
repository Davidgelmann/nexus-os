#include "updatecenterfixture.h"

namespace
{

constexpr auto Service = "io.github.davidgelmann.Nexus1"_L1;
constexpr auto RecoveryService = "io.github.davidgelmann.NexusRecovery1"_L1;

constexpr qint64 Day = 86400;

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
<method name="CreateSnapshot"><arg type="s" direction="in"/><arg type="s" direction="out"/></method>
<method name="RestoreSnapshot"><arg type="s" direction="in"/></method>)"_L1;
constexpr auto PowerMethods = R"(<method name="Perform"><arg type="s" direction="in"/></method>)"_L1;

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

void UpdateCenterFixture::initTestCase()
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

void UpdateCenterFixture::init()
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
    m_recovery->set(u"BootedSnapshot"_s, QString());
    m_recovery->set(u"Snapshots"_s, QVariantList{QVariantMap{{u"id"_s, u"1"_s},
                                                             {u"created"_s, now() - 3 * Day},
                                                             {u"kind"_s, u"update"_s},
                                                             {u"description"_s, u"Before updates"_s}}});
}

void UpdateCenterFixture::cleanup()
{
    m_engine.reset();
    m_window = nullptr;
    stopServices();
    m_updates.reset();
    m_flatpak.reset();
    m_power.reset();
    m_recovery.reset();
}

void UpdateCenterFixture::cleanupTestCase()
{
    m_daemon.terminate();
    m_daemon.waitForFinished();
}

void UpdateCenterFixture::writeFile(const QString &name, const QByteArray &data)
{
    QFile file(m_files.filePath(name));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
}

void UpdateCenterFixture::startServices()
{
    QVERIFY(mockBus().registerService(Service));
    QVERIFY(mockBus().registerService(RecoveryService));
}

void UpdateCenterFixture::stopServices()
{
    mockBus().unregisterService(Service);
    mockBus().unregisterService(RecoveryService);
}

void UpdateCenterFixture::load()
{
    m_engine = std::make_unique<QQmlApplicationEngine>();
    m_engine->setInitialProperties(
        {{u"logDirectory"_s, m_files.path()}, {u"offlineResultFile"_s, m_files.filePath(u"offline"_s)}});
    // Waiting for animations would take most of the time.
    setMotion(false);
    m_window = apptest::loadWindow(*m_engine, "Nexus.UpdateCenter");
    QVERIFY(m_window != nullptr);
}

void UpdateCenterFixture::setMotion(bool enabled)
{
    theme()->setProperty("reducedMotion", !enabled);
}

void UpdateCenterFixture::showPage(const QString &page)
{
    m_window->setProperty("currentPage", page);
    QTRY_VERIFY(item(u"pages"_s)->property("settled").toBool());
}

QQuickItem *UpdateCenterFixture::item(const QString &name) const
{
    return m_window != nullptr ? apptest::findByName(m_window, name) : nullptr;
}

QString UpdateCenterFixture::text(const char *name) const
{
    const QQuickItem *found = item(QString::fromLatin1(name));
    return found != nullptr ? found->property("text").toString() : QString();
}

double UpdateCenterFixture::progress() const
{
    const QQuickItem *bar = item(u"progress"_s);
    return bar != nullptr ? bar->property("value").toDouble() : -1;
}

void UpdateCenterFixture::click(const char *name)
{
    const QString id = QString::fromLatin1(name);
    QRectF place;
    int still = 0;
    const auto rests = [&] {
        const QQuickItem *found = item(id);
        const QRectF current =
            found != nullptr && found->isEnabled() ? found->mapRectToScene(found->boundingRect()) : QRectF();
        still = !current.isEmpty() && current == place ? still + 1 : 0;
        place = current;
        return still >= 3;
    };
    QTRY_VERIFY2(rests(), name);
    QQuickItem *found = item(id);
    QVERIFY2(found != nullptr, name);
    if (!QRectF(QPointF(), m_window->size()).contains(place.center())) {
        // Below the edge of the window.
        found->forceActiveFocus(Qt::TabFocusReason);
        QTRY_VERIFY2(rests() && QRectF(QPointF(), m_window->size()).contains(place.center()), name);
    }
    apptest::click(found);
}

void UpdateCenterFixture::picture(const QString &name, bool all)
{
    if (!theme()->property("reducedMotion").toBool()) {
        QTest::qWait(600);
    }
    const auto save = [&](const QString &suffix) {
        QTest::qWait(60);
        QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR), u"update-center-"_s + name + suffix));
    };
    save({});
    if (!all) {
        return;
    }
    const QVariant mode = theme()->property("mode");
    const QSize size = m_window->size();
    theme()->setProperty("mode", 2);
    save(u"-dark"_s);
    m_window->resize(480, 860);
    save(u"-narrow-dark"_s);
    theme()->setProperty("mode", 1);
    save(u"-narrow"_s);
    theme()->setProperty("mode", mode);
    m_window->resize(size);
}
