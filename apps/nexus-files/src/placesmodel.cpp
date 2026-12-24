#include "placesmodel.h"

#include "filenames.h"

#include <Solid/Device>
#include <Solid/DeviceNotifier>
#include <Solid/OpticalDisc>
#include <Solid/OpticalDrive>
#include <Solid/StorageAccess>
#include <Solid/StorageDrive>
#include <Solid/StorageVolume>

#include <QDir>
#include <QLoggingCategory>
#include <QStandardPaths>

#include <algorithm>
#include <iterator>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcPlaces, "nexus.files.places")

namespace
{

Solid::StorageDrive *driveOf(Solid::Device device)
{
    while (device.isValid()) {
        if (auto *drive = device.as<Solid::StorageDrive>()) {
            return drive;
        }
        device = device.parent();
    }
    return nullptr;
}

QString symbolOf(const Solid::Device &device)
{
    if (device.is<Solid::OpticalDisc>()) {
        return u"media-optical-symbolic"_s;
    }
    const Solid::StorageDrive *drive = driveOf(device);
    return drive != nullptr && (drive->isRemovable() || drive->isHotpluggable()) ? u"drive-removable-media-symbolic"_s
                                                                                 : u"drive-harddisk-symbolic"_s;
}

} // namespace

PlacesModel::PlacesModel(QObject *parent)
    : QAbstractListModel(parent)
{
    m_places.push_back({.name = tr("Home"),
                        .symbol = u"user-home-symbolic"_s,
                        .url = QUrl::fromLocalFile(QDir::homePath()),
                        .udi = {}});
    addFolder(QStandardPaths::DesktopLocation, tr("Desktop"), u"user-desktop-symbolic"_s);
    addFolder(QStandardPaths::DocumentsLocation, tr("Documents"), u"folder-documents-symbolic"_s);
    addFolder(QStandardPaths::DownloadLocation, tr("Downloads"), u"folder-download-symbolic"_s);
    addFolder(QStandardPaths::MusicLocation, tr("Music"), u"folder-music-symbolic"_s);
    addFolder(QStandardPaths::PicturesLocation, tr("Pictures"), u"folder-pictures-symbolic"_s);
    addFolder(QStandardPaths::MoviesLocation, tr("Videos"), u"folder-videos-symbolic"_s);
    m_places.push_back({.name = tr("Trash"), .symbol = u"user-trash-symbolic"_s, .url = QUrl(u"trash:/"_s), .udi = {}});

    const QList<Solid::Device> devices = Solid::Device::listFromType(Solid::DeviceInterface::StorageAccess);
    for (const Solid::Device &device : devices) {
        addDrive(device.udi());
    }
    const Solid::DeviceNotifier *notifier = Solid::DeviceNotifier::instance();
    connect(notifier, &Solid::DeviceNotifier::deviceAdded, this, &PlacesModel::addDrive);
    connect(notifier, &Solid::DeviceNotifier::deviceRemoved, this, &PlacesModel::removeDrive);
}

void PlacesModel::addFolder(int location, const QString &name, const QString &symbol)
{
    const QString path = QStandardPaths::writableLocation(static_cast<QStandardPaths::StandardLocation>(location));
    // A folder that is not set up points to the home folder.
    if (path.isEmpty() || !QDir(path).exists() || QDir(path) == QDir::home()) {
        return;
    }
    m_places.push_back({.name = name, .symbol = symbol, .url = QUrl::fromLocalFile(path), .udi = {}});
}

bool PlacesModel::isUserMount(const QString &path)
{
    static const QStringList system{u"/boot"_s, u"/efi"_s, u"/usr"_s, u"/var"_s, u"/etc"_s,  u"/snap"_s,
                                    u"/proc"_s, u"/sys"_s, u"/dev"_s, u"/tmp"_s, u"/cdrom"_s};
    const QString clean = QDir::cleanPath(path);
    if (clean == "/"_L1 || clean == "/home"_L1) {
        return false;
    }
    return std::none_of(system.cbegin(), system.cend(),
                        [&clean](const QString &folder) { return clean == folder || clean.startsWith(folder + u'/'); });
}

void PlacesModel::addDrive(const QString &udi)
{
    const Solid::Device device(udi);
    const auto *access = device.as<Solid::StorageAccess>();
    if (access == nullptr || rowForUdi(udi) >= 0) {
        return;
    }
    const auto *volume = device.as<Solid::StorageVolume>();
    if (access->isIgnored() || (volume != nullptr && volume->isIgnored()) ||
        (access->isAccessible() && !isUserMount(access->filePath()))) {
        return;
    }
    Place place{.name = filenames::forDisplay(device.displayName()), .symbol = symbolOf(device), .url = {}, .udi = udi};
    if (access->isAccessible()) {
        place.url = QUrl::fromLocalFile(access->filePath());
    }
    qCDebug(lcPlaces) << "Drive" << udi << place.name << place.url;
    connect(access, &Solid::StorageAccess::accessibilityChanged, this,
            [this](bool /*accessible*/, const QString &changed) { updateDrive(changed); });
    connect(access, &Solid::StorageAccess::setupDone, this, &PlacesModel::handleSetup);
    connect(access, &Solid::StorageAccess::teardownDone, this, &PlacesModel::handleTeardown);

    beginInsertRows({}, count(), count());
    m_places.push_back(std::move(place));
    endInsertRows();
    Q_EMIT countChanged();
}

void PlacesModel::removeDrive(const QString &udi)
{
    const int row = rowForUdi(udi);
    if (row < 0) {
        return;
    }
    beginRemoveRows({}, row, row);
    m_places.erase(m_places.begin() + row);
    endRemoveRows();
    Q_EMIT countChanged();
    if (row < count()) {
        rowChanged(row);
    }
}

void PlacesModel::updateDrive(const QString &udi)
{
    const int row = rowForUdi(udi);
    const Solid::Device device(udi);
    const auto *access = device.as<Solid::StorageAccess>();
    if (row < 0 || access == nullptr) {
        return;
    }
    m_places[static_cast<std::size_t>(row)].url =
        access->isAccessible() ? QUrl::fromLocalFile(access->filePath()) : QUrl();
    rowChanged(row);
}

int PlacesModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant PlacesModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Place &place = m_places[static_cast<std::size_t>(index.row())];
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return place.name;
    case SymbolRole:
        return place.symbol;
    case UrlRole:
        return place.url;
    case DriveRole:
        return !place.udi.isEmpty();
    case MountedRole:
        return !place.udi.isEmpty() && !place.url.isEmpty();
    case BusyRole:
        return place.busy;
    case FirstDriveRole:
        return isFirstDrive(index.row());
    default:
        return {};
    }
}

QHash<int, QByteArray> PlacesModel::roleNames() const
{
    return {{NameRole, "name"},
            {SymbolRole, "symbol"},
            {UrlRole, "url"},
            {DriveRole, "drive"},
            {MountedRole, "mounted"},
            {BusyRole, "busy"},
            {FirstDriveRole, "firstDrive"}};
}

int PlacesModel::rowForUrl(const QUrl &url) const
{
    const QUrl wanted = filenames::cleaned(url);
    int best = -1;
    qsizetype bestLength = -1;
    for (int row = 0; row < count(); ++row) {
        const QUrl place = filenames::cleaned(m_places[static_cast<std::size_t>(row)].url);
        if (place.isEmpty() || place.scheme() != wanted.scheme()) {
            continue;
        }
        const QString path = place.path();
        const bool contains =
            wanted.path() == path || wanted.path().startsWith(path.endsWith(u'/') ? path : path + u'/');
        if (contains && path.size() > bestLength) {
            best = row;
            bestLength = path.size();
        }
    }
    return best;
}

void PlacesModel::open(int row)
{
    if (row < 0 || row >= count()) {
        return;
    }
    const Place &place = m_places[static_cast<std::size_t>(row)];
    if (!place.url.isEmpty()) {
        Q_EMIT opened(place.url);
        return;
    }
    Solid::Device device(place.udi);
    auto *access = device.as<Solid::StorageAccess>();
    if (access == nullptr || place.busy) {
        return;
    }
    setBusy(row, true);
    if (!access->setup()) {
        setBusy(row, false);
        Q_EMIT failed(tr("“%1” could not be opened.").arg(place.name));
    }
}

void PlacesModel::eject(int row)
{
    if (row < 0 || row >= count()) {
        return;
    }
    const Place place = m_places[static_cast<std::size_t>(row)];
    Solid::Device device(place.udi);
    auto *access = device.as<Solid::StorageAccess>();
    if (access == nullptr || place.busy || place.url.isEmpty()) {
        return;
    }
    Q_EMIT aboutToEject(place.url);
    setBusy(row, true);
    if (!access->teardown()) {
        setBusy(row, false);
        Q_EMIT failed(tr("“%1” could not be ejected.").arg(place.name));
    }
}

void PlacesModel::handleSetup(Solid::ErrorType error, const QVariant &details, const QString &udi)
{
    const int row = rowForUdi(udi);
    if (row < 0 || !m_places[static_cast<std::size_t>(row)].busy) {
        return;
    }
    setBusy(row, false);
    updateDrive(udi);
    const Place place = m_places[static_cast<std::size_t>(row)];
    if (error == Solid::NoError && !place.url.isEmpty()) {
        Q_EMIT opened(place.url);
    } else if (error != Solid::UserCanceled) {
        qCWarning(lcPlaces) << "Mounting" << udi << "failed:" << error << details;
        Q_EMIT failed(tr("“%1” could not be opened. %2").arg(place.name, details.toString()).trimmed());
    }
}

void PlacesModel::handleTeardown(Solid::ErrorType error, const QVariant &details, const QString &udi)
{
    const int row = rowForUdi(udi);
    if (row < 0 || !m_places[static_cast<std::size_t>(row)].busy) {
        return;
    }
    setBusy(row, false);
    updateDrive(udi);
    const QString name = m_places[static_cast<std::size_t>(row)].name;
    if (error == Solid::NoError) {
        Solid::Device drive = Solid::Device(udi).parent();
        if (auto *optical = drive.as<Solid::OpticalDrive>()) {
            optical->eject();
        }
        Q_EMIT ejected(name);
    } else if (error == Solid::DeviceBusy) {
        Q_EMIT failed(tr("“%1” is still in use. Close the files on it and try again.").arg(name));
    } else if (error != Solid::UserCanceled) {
        qCWarning(lcPlaces) << "Unmounting" << udi << "failed:" << error << details;
        Q_EMIT failed(tr("“%1” could not be ejected. %2").arg(name, details.toString()).trimmed());
    }
}

void PlacesModel::setBusy(int row, bool busy)
{
    m_places[static_cast<std::size_t>(row)].busy = busy;
    rowChanged(row);
}

int PlacesModel::rowForUdi(const QString &udi) const
{
    const auto found =
        std::find_if(m_places.cbegin(), m_places.cend(), [&udi](const Place &place) { return place.udi == udi; });
    return found == m_places.cend() ? -1 : static_cast<int>(std::distance(m_places.cbegin(), found));
}

bool PlacesModel::isFirstDrive(int row) const
{
    const auto index = static_cast<std::size_t>(row);
    return !m_places[index].udi.isEmpty() && (index == 0 || m_places[index - 1].udi.isEmpty());
}

void PlacesModel::rowChanged(int row)
{
    Q_EMIT dataChanged(index(row), index(row));
}
