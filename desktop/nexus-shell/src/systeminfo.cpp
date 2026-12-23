#include "systeminfo.h"

#include "systemreaders.h"

#include <QFile>
#include <QGuiApplication>
#include <QSysInfo>

SystemInfo::SystemInfo(QObject *parent)
    : QObject(parent)
{
    // os-release(5): /etc/os-release takes precedence over /usr/lib/os-release.
    const QString etcPath = QStringLiteral("/etc/os-release");
    const QString osReleasePath = QFile::exists(etcPath) ? etcPath : QStringLiteral("/usr/lib/os-release");
    if (const auto contents = nexus::readSystemFile(osReleasePath)) {
        const nexus::OsRelease osRelease = nexus::parseOsRelease(*contents);
        m_osName = osRelease.value(QStringLiteral("PRETTY_NAME"), osRelease.value(QStringLiteral("NAME")));
    }
    if (const auto contents = nexus::readSystemFile(QStringLiteral("/proc/meminfo"))) {
        m_memoryTotalBytes = nexus::parseMemTotalBytes(*contents).value_or(0);
    }
}

QString SystemInfo::kernelVersion() const
{
    return QSysInfo::kernelVersion();
}

QString SystemInfo::architecture() const
{
    return QSysInfo::currentCpuArchitecture();
}

QString SystemInfo::displayPlatform() const
{
    return QGuiApplication::platformName();
}

QString SystemInfo::qtVersion() const
{
    return QString::fromLatin1(qVersion());
}
