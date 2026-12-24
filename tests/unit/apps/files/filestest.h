#pragma once

#include "fileoperations.h"
#include "filenames.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTest>

/// Helpers for tests that work with files. All of them stay in temporary
/// folders.
namespace filestest
{

/// A D-Bus session of its own, through which KIO reports changes in the trash.
/// Create it before anything uses the session bus.
class PrivateBus
{
public:
    PrivateBus()
    {
        m_daemon.start(QStringLiteral("dbus-daemon"), {QStringLiteral("--session"), QStringLiteral("--print-address"),
                                                       QStringLiteral("--nofork")});
        if (m_daemon.waitForReadyRead(5000)) {
            qputenv("DBUS_SESSION_BUS_ADDRESS", m_daemon.readLine().trimmed());
            m_running = true;
        }
    }
    ~PrivateBus()
    {
        m_daemon.terminate();
        m_daemon.waitForFinished();
    }
    Q_DISABLE_COPY_MOVE(PrivateBus)
    [[nodiscard]] bool isRunning() const { return m_running; }

private:
    QProcess m_daemon;
    bool m_running = false;
};

inline void write(const QString &path, const QByteArray &content)
{
    QVERIFY2(QDir().mkpath(QFileInfo(path).path()), qPrintable(path));
    QFile file(path);
    QVERIFY2(file.open(QIODevice::WriteOnly), qPrintable(path));
    QCOMPARE(file.write(content), content.size());
}

/// Content of a file, or "<missing>".
inline QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("<missing>");
}

inline QUrl url(const QString &path)
{
    return QUrl::fromLocalFile(path);
}

inline QStringList names(const QString &folder)
{
    return QDir(folder).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
}

/// Where the made up stick is mounted. Nothing needs to exist there.
inline QString stickPath()
{
    return QStringLiteral("/media/me/STICK");
}

/// Lets Solid read made up drives from a file instead of asking udisks. Call it
/// before anything uses Solid.
inline void makeDrives(const QString &folder)
{
    const QString file = folder + QStringLiteral("/drives.xml");
    write(file, QStringLiteral(R"(<machine>
<device udi="/org/kde/solid/fakehw/computer"><property key="name">Computer</property></device>
<device udi="/org/kde/solid/fakehw/disk">
<property key="name">Stick</property>
<property key="interfaces">StorageDrive,Block</property>
<property key="isRemovable">true</property><property key="isHotpluggable">true</property>
<property key="parent">/org/kde/solid/fakehw/computer</property>
</device>
<device udi="/org/kde/solid/fakehw/volume">
<property key="name">STICK</property>
<property key="interfaces">Block,StorageVolume,StorageAccess</property>
<property key="isIgnored">false</property><property key="isMounted">true</property>
<property key="mountPoint">%1</property>
<property key="usage">filesystem</property><property key="fsType">vfat</property>
<property key="parent">/org/kde/solid/fakehw/disk</property>
</device>
</machine>)")
                    .arg(stickPath())
                    .toUtf8());
    qputenv("SOLID_FAKEHW", file.toUtf8());
}

} // namespace filestest
