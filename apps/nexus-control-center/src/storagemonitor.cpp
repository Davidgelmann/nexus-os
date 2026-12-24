#include "storagemonitor.h"

#include <KIO/DirectorySizeJob>
#include <KIO/EmptyTrashJob>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QStandardPaths>
#include <QtConcurrentRun>

#include <algorithm>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(logStorage, "nexus.controlcenter.storage")

using DBusInterfaces = QMap<QString, QVariantMap>;
using DBusObjects = QMap<QDBusObjectPath, DBusInterfaces>;

namespace
{

const QString DisksService = u"org.freedesktop.UDisks2"_s;
const QString DisksPath = u"/org/freedesktop/UDisks2"_s;
const QString DisksInterface = u"org.freedesktop.DBus.ObjectManager"_s;

QStringList preciousFolders()
{
    QStringList result;
    for (const auto location :
         {QStandardPaths::GenericDataLocation, QStandardPaths::GenericConfigLocation,
          QStandardPaths::GenericStateLocation, QStandardPaths::DesktopLocation, QStandardPaths::DocumentsLocation,
          QStandardPaths::DownloadLocation, QStandardPaths::PicturesLocation, QStandardPaths::MusicLocation,
          QStandardPaths::MoviesLocation}) {
        result.append(QStandardPaths::writableLocation(location));
    }
    return result;
}

FolderResult measureCache(const QString &path)
{
    // A cache that nobody has used yet is just empty.
    if (!QFileInfo::exists(path)) {
        return {};
    }
    return isSafeCache(path, QDir::homePath(), preciousFolders()) ? measureFolder(path) : FolderResult{.valid = false};
}

FolderResult emptySafeCache(const QString &path)
{
    // Checked again, because the folder may have changed since it was measured.
    return isSafeCache(path, QDir::homePath(), preciousFolders()) ? emptyFolder(path) : FolderResult{.valid = false};
}

QVariantMap describeDisk(const DBusInterfaces &interfaces)
{
    const QVariantMap drive = interfaces.value(u"org.freedesktop.UDisks2.Drive"_s);
    // Card readers and DVD drives without a medium have no size.
    const auto size = drive.value(u"Size"_s).toULongLong();
    if (drive.isEmpty() || size == 0) {
        return {};
    }
    const QString model = drive.value(u"Model"_s).toString();
    const QString vendor = drive.value(u"Vendor"_s).toString();
    const QVariantMap ata = interfaces.value(u"org.freedesktop.UDisks2.Drive.Ata"_s);
    const QVariantMap nvme = interfaces.value(u"org.freedesktop.UDisks2.NVMe.Controller"_s);
    return {{u"name"_s, model.startsWith(vendor) ? model : (vendor + u' ' + model).simplified()},
            {u"size"_s, static_cast<double>(size)},
            {u"bus"_s, drive.value(u"ConnectionBus"_s).toString()},
            // 0: does not turn, -1: turns at an unknown speed.
            {u"solidState"_s, drive.value(u"RotationRate"_s, -1).toInt() == 0},
            {u"removable"_s, drive.value(u"Removable"_s).toBool()},
            {u"failing"_s,
             ata.value(u"SmartFailing"_s).toBool() || !nvme.value(u"SmartCriticalWarning"_s).toStringList().isEmpty()}};
}

} // namespace

StorageMonitor::StorageMonitor(QObject *parent)
    : QObject(parent)
{
    m_timer.setInterval(std::chrono::seconds(10));
    connect(&m_timer, &QTimer::timeout, this, &StorageMonitor::readMounts);
    // UDisks2 sends several signals for one disk.
    m_disksChanged.setSingleShot(true);
    m_disksChanged.setInterval(std::chrono::milliseconds(500));
    connect(&m_disksChanged, &QTimer::timeout, this, &StorageMonitor::readDisks);
    for (const auto &signal : {u"InterfacesAdded"_s, u"InterfacesRemoved"_s}) {
        QDBusConnection::systemBus().connect(DisksService, DisksPath, DisksInterface, signal, this,
                                             SLOT(onDisksChanged()));
    }
    // Not read when it leaves, because the call would start it again.
    auto *presence = new QDBusServiceWatcher(DisksService, QDBusConnection::systemBus(),
                                             QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(presence, &QDBusServiceWatcher::serviceRegistered, this, &StorageMonitor::onDisksChanged);
    connect(presence, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        m_disksChanged.stop();
        m_disks.clear();
        m_disksKnown = false;
        Q_EMIT disksChanged();
    });
    connect(&m_mounts, &QFutureWatcherBase::finished, this, [this] { setFileSystems(m_mounts.result()); });
    connect(&m_measured, &QFutureWatcherBase::finished, this, [this] {
        const FolderResult result = m_measured.result();
        m_cacheUsable = result.valid;
        m_cacheSize = result.valid ? static_cast<double>(result.bytes) : -1;
        Q_EMIT cleanupChanged();
    });
    connect(&m_emptied, &QFutureWatcherBase::finished, this, [this] {
        const FolderResult result = m_emptied.result();
        m_cleaning = false;
        Q_EMIT cleanupChanged();
        if (result.valid) {
            Q_EMIT cacheEmptied(static_cast<double>(result.bytes), result.failures);
        } else {
            Q_EMIT failed(tr("The cache folder could not be opened."));
        }
        // Replaces a count that began before the files were gone.
        m_measured.setFuture(QtConcurrent::run(measureCache, cacheFolder()));
        readMounts();
    });
}

QString StorageMonitor::cacheFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
}

void StorageMonitor::setActive(bool active)
{
    if (m_active == active) {
        return;
    }
    m_active = active;
    if (active) {
        m_timer.start();
        readMounts();
    } else {
        m_timer.stop();
    }
    Q_EMIT activeChanged();
}

void StorageMonitor::readMounts()
{
    if (!m_mounts.isRunning()) {
        m_mounts.setFuture(QtConcurrent::run(readFileSystems));
    }
}

void StorageMonitor::setFileSystems(const QList<FileSystem> &fileSystems)
{
    QVariantList list;
    for (const FileSystem &fileSystem : fileSystems) {
        list.append(QVariantMap{{u"device"_s, fileSystem.device},
                                {u"mountPoint"_s, fileSystem.mountPoint},
                                {u"type"_s, fileSystem.type},
                                {u"total"_s, static_cast<double>(fileSystem.total)},
                                {u"available"_s, static_cast<double>(fileSystem.available)},
                                {u"readOnly"_s, fileSystem.readOnly}});
    }
    if (list != m_fileSystems) {
        m_fileSystems = list;
        Q_EMIT fileSystemsChanged();
    }
}

void StorageMonitor::onDisksChanged()
{
    m_disksChanged.start();
}

void StorageMonitor::readDisks()
{
    qDBusRegisterMetaType<DBusInterfaces>();
    qDBusRegisterMetaType<DBusObjects>();
    const QDBusMessage message =
        QDBusMessage::createMethodCall(DisksService, DisksPath, DisksInterface, u"GetManagedObjects"_s);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<DBusObjects> reply = *watcher;
        m_disks.clear();
        m_disksKnown = !reply.isError();
        if (reply.isError()) {
            qCWarning(logStorage, "UDisks2 does not answer: %s", qPrintable(reply.error().message()));
        } else {
            const DBusObjects objects = reply.value();
            for (const DBusInterfaces &interfaces : objects) {
                const QVariantMap disk = describeDisk(interfaces);
                if (!disk.isEmpty()) {
                    m_disks.append(disk);
                }
            }
        }
        Q_EMIT disksChanged();
    });
}

void StorageMonitor::measure()
{
    if (!m_measured.isRunning()) {
        m_measured.setFuture(QtConcurrent::run(measureCache, cacheFolder()));
    }
    measureTrash();
}

void StorageMonitor::measureTrash()
{
    // KIO also knows the trash folders on other disks.
    KIO::DirectorySizeJob *job = KIO::directorySize(QUrl(u"trash:/"_s));
    connect(job, &KJob::result, this, [this, job] {
        if (job->error() != 0) {
            qCWarning(logStorage, "The trash cannot be read: %s", qPrintable(job->errorString()));
        }
        m_trashSize = job->error() == 0 ? static_cast<double>(job->totalSize()) : -1;
        Q_EMIT cleanupChanged();
    });
}

void StorageMonitor::emptyCache()
{
    if (m_cleaning) {
        return;
    }
    m_cleaning = true;
    Q_EMIT cleanupChanged();
    m_emptied.setFuture(QtConcurrent::run(emptySafeCache, cacheFolder()));
}

void StorageMonitor::emptyTrash()
{
    if (m_cleaning) {
        return;
    }
    m_cleaning = true;
    Q_EMIT cleanupChanged();
    KIO::EmptyTrashJob *job = KIO::emptyTrash();
    connect(job, &KJob::result, this, [this, job] {
        m_cleaning = false;
        Q_EMIT cleanupChanged();
        if (job->error() == 0) {
            Q_EMIT trashEmptied();
        } else {
            Q_EMIT failed(job->errorString());
        }
        measureTrash();
        readMounts();
    });
}
