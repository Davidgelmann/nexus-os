#include "systeminformation.h"

#include <KCoreAddons>

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QSysInfo>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace
{

QStringList readLines(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QString::fromUtf8(file.readAll()).split(u'\n', Qt::SkipEmptyParts);
}

QHash<QString, QString> readRelease(const QString &path)
{
    QHash<QString, QString> values;
    const QStringList lines = readLines(path);
    for (const QString &line : lines) {
        QString value = line.section(u'=', 1).trimmed();
        if (value.size() >= 2 && (value.startsWith(u'"') || value.startsWith(u'\'')) && value.endsWith(value.front())) {
            value = value.sliced(1, value.size() - 2);
        }
        values.insert(line.section(u'=', 0, 0).trimmed(), value);
    }
    return values;
}

} // namespace

SystemInformation::SystemInformation(QObject *parent)
    : SystemInformation(QString(), parent)
{
}

SystemInformation::SystemInformation(const QString &root, QObject *parent)
    : QObject(parent)
    , m_root(root)
    , m_release(readRelease(root + "/etc/os-release"_L1))
{
    const QStringList processors = readLines(root + "/proc/cpuinfo"_L1);
    for (const QString &line : processors) {
        if (line.startsWith("model name"_L1)) {
            m_processor = line.section(u':', 1).simplified();
            break;
        }
    }
    const QStringList memory = readLines(root + "/proc/meminfo"_L1);
    for (const QString &line : memory) {
        if (line.startsWith("MemTotal:"_L1)) {
            m_memory = line.section(u':', 1).simplified().section(u' ', 0, 0).toLongLong() * 1024;
            break;
        }
    }
}

QString SystemInformation::version() const
{
    if (m_release.value(u"ID"_s).startsWith("nexus"_L1)) {
        return m_release.value(u"VERSION"_s, m_release.value(u"VERSION_ID"_s));
    }
    // NEXUS programs on another system know only their own version.
    return QCoreApplication::applicationVersion();
}

QString SystemInformation::base() const
{
    if (!m_release.value(u"ID"_s).startsWith("nexus"_L1)) {
        return m_release.value(u"PRETTY_NAME"_s);
    }
    const QString codename = m_release.value(u"UBUNTU_CODENAME"_s);
    return codename.isEmpty() ? m_release.value(u"ID_LIKE"_s) : u"Ubuntu, %1"_s.arg(codename);
}

QString SystemInformation::kernel()
{
    return QSysInfo::kernelType() + u' ' + QSysInfo::kernelVersion();
}

QString SystemInformation::memory() const
{
    return m_memory > 0 ? formatBytes(double(m_memory)) : QString();
}

QString SystemInformation::formatBytes(double bytes)
{
    return QLocale().formattedDataSize(qint64(bytes), 1, QLocale::DataSizeTraditionalFormat);
}

QString SystemInformation::qtVersion()
{
    return QString::fromLatin1(qVersion());
}

QString SystemInformation::frameworksVersion()
{
    return KCoreAddons::versionString();
}

QUrl SystemInformation::license() const
{
    const QString path = m_root + "/usr/share/common-licenses/GPL-3"_L1;
    return QFileInfo::exists(path) ? QUrl::fromLocalFile(path) : QUrl();
}
