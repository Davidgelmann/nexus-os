#include "catalogue.h"

#include "applicationid.h"
#include "markup.h"

#include <AppStreamQt/bundle.h>
#include <AppStreamQt/category.h>
#include <AppStreamQt/component-box.h>
#include <AppStreamQt/developer.h>
#include <AppStreamQt/icon.h>
#include <AppStreamQt/image.h>
#include <AppStreamQt/launchable.h>
#include <AppStreamQt/pool.h>
#include <AppStreamQt/release-list.h>
#include <AppStreamQt/release.h>
#include <AppStreamQt/screenshot.h>

#include <QLoggingCategory>
#include <QUrl>
#include <QtConcurrentRun>

#include <optional>
#include <utility>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcCatalogue, "nexus.store.catalogue")

/// Only used in the background thread.
struct Catalogue::State {
    std::unique_ptr<AppStream::Pool> pool;
};

namespace
{

constexpr int maximumScreenshots = 8;

/// The Flatpak ID in "app/ID/ARCHITECTURE/BRANCH", or empty.
QString flatpakId(const AppStream::Component &component)
{
    const QStringList parts = component.bundle(AppStream::Bundle::KindFlatpak).id().split(u'/');
    return parts.size() == 4 && parts.at(0) == "app"_L1 && applicationid::isValid(parts.at(1)) ? parts.at(1)
                                                                                               : QString();
}

QString iconOf(const AppStream::Component &component)
{
    QString best;
    uint bestWidth = 0;
    const auto icons = component.icons();
    for (const AppStream::Icon &icon : icons) {
        const bool file = icon.kind() == AppStream::Icon::KindCached || icon.kind() == AppStream::Icon::KindLocal;
        // Remote icons are left out: a list must not contact servers.
        if (file && icon.url().isLocalFile() && icon.width() >= bestWidth) {
            best = icon.url().toLocalFile();
            bestWidth = icon.width();
        }
    }
    if (best.isEmpty()) {
        for (const AppStream::Icon &icon : icons) {
            if (icon.kind() == AppStream::Icon::KindStock) {
                return icon.name();
            }
        }
    }
    return best;
}

std::optional<AppStream::Release> newestRelease(const AppStream::Component &component)
{
    std::optional<AppStream::Release> newest;
    const auto releases = component.releasesPlain().entries();
    for (const AppStream::Release &release : releases) {
        if (release.kind() == AppStream::Release::KindStable &&
            (!newest || release.timestamp() > newest->timestamp())) {
            newest = release;
        }
    }
    return newest;
}

QList<Offer> offersOf(const AppStream::Component &component)
{
    const auto release = newestRelease(component);
    const QString version = release ? markup::line(release->version()) : QString();
    if (const QString id = flatpakId(component); !id.isEmpty()) {
        return {{.source = FlatpakSourceId, .handle = id, .version = version}};
    }
    QList<Offer> offers;
    const QStringList packages = component.packageNames();
    if (!packages.isEmpty()) {
        offers.append({.source = UbuntuSourceId, .handle = packages.first(), .version = version});
    }
    return offers;
}

QStringList desktopIdsOf(const AppStream::Component &component)
{
    QStringList ids = component.launchable(AppStream::Launchable::KindDesktopId).entries();
    if (ids.isEmpty()) {
        ids.append(applicationid::key(component.id()) + ".desktop"_L1);
    }
    return ids;
}

void fillGap(QString &target, const QString &value)
{
    if (target.isEmpty()) {
        target = value;
    }
}

void merge(Entry &entry, const AppStream::Component &component, const QStringList &categories)
{
    fillGap(entry.name, markup::line(component.name()));
    fillGap(entry.summary, markup::line(component.summary()));
    fillGap(entry.icon, iconOf(component));
    fillGap(entry.developer, markup::line(component.developer().name()));
    for (const QString &category : categories) {
        if (!entry.categories.contains(category)) {
            entry.categories.append(category);
        }
    }
    const QStringList desktopIds = desktopIdsOf(component);
    for (const QString &id : desktopIds) {
        if (!entry.desktopIds.contains(id)) {
            entry.desktopIds.append(id);
        }
    }
    const auto release = newestRelease(component);
    if (release && release->timestamp() <= QDateTime::currentDateTime() &&
        (!entry.released.isValid() || release->timestamp() > entry.released)) {
        entry.released = release->timestamp();
    }
    const QList<Offer> offers = offersOf(component);
    for (const Offer &offer : offers) {
        if (entry.offer(offer.source) == nullptr) {
            entry.offers.append(offer);
        }
    }
}

CatalogueData readEntries(const AppStream::Pool &pool)
{
    CatalogueData data;
    const QList<AppStream::Category> categories = getDefaultCategories(false);
    QHash<QString, qsizetype> places;
    const auto components = pool.componentsByKind(AppStream::Component::KindDesktopApp).toList();
    for (const AppStream::Component &component : components) {
        if (!applicationid::isValid(component.id()) || component.name().isEmpty() || offersOf(component).isEmpty()) {
            continue;
        }
        QStringList memberships;
        for (const AppStream::Category &category : categories) {
            if (component.isMemberOfCategory(category)) {
                memberships.append(category.id());
            }
        }
        const QString key = applicationid::key(component.id());
        auto place = places.constFind(key);
        if (place == places.cend()) {
            place = places.insert(key, data.entries.size());
            Entry entry;
            entry.key = key;
            data.entries.append(entry);
        }
        merge(data.entries[*place], component, memberships);
    }
    for (const AppStream::Category &category : categories) {
        const auto count = std::count_if(data.entries.cbegin(), data.entries.cend(), [&category](const Entry &entry) {
            return entry.categories.contains(category.id());
        });
        if (count > 0) {
            data.categories.append(
                {.id = category.id(), .name = category.name(), .icon = category.icon(), .count = int(count)});
        }
    }
    return data;
}

QString httpsAddress(const QUrl &url)
{
    return url.isValid() && url.scheme() == "https"_L1 && !url.host().isEmpty() ? url.toString(QUrl::FullyEncoded)
                                                                                : QString();
}

QVariantList screenshotsOf(const AppStream::Component &component)
{
    QVariantList list;
    const auto screenshots = component.screenshotsAll();
    for (const AppStream::Screenshot &screenshot : screenshots) {
        if (screenshot.mediaKind() != AppStream::Screenshot::MediaKindImage || list.size() >= maximumScreenshots) {
            continue;
        }
        // The smallest thumbnail that is sharp in the strip, and the original.
        constexpr uint stripWidth = 600;
        QString thumbnail;
        QString picture;
        uint thumbnailWidth = 0;
        const auto images = screenshot.images();
        for (const AppStream::Image &image : images) {
            const QString address = httpsAddress(image.url());
            if (address.isEmpty()) {
                continue;
            }
            if (image.kind() == AppStream::Image::KindSource) {
                picture = address;
            } else if (thumbnail.isEmpty() ||
                       (thumbnailWidth < stripWidth ? image.width() > thumbnailWidth
                                                    : image.width() >= stripWidth && image.width() < thumbnailWidth)) {
                thumbnail = address;
                thumbnailWidth = image.width();
            }
        }
        fillGap(thumbnail, picture);
        fillGap(picture, thumbnail);
        if (!picture.isEmpty()) {
            list.append(QVariantMap{{u"thumbnail"_s, thumbnail},
                                    {u"picture"_s, picture},
                                    {u"caption"_s, markup::line(screenshot.caption())}});
        }
    }
    return list;
}

QList<AppStream::Component> componentsFor(const AppStream::Pool &pool, const QString &key)
{
    return pool.componentsById(key).toList() + pool.componentsById(key + ".desktop"_L1).toList();
}

EntryTexts readTexts(const AppStream::Pool &pool, const QString &key, const QString &source)
{
    QList<AppStream::Component> components = componentsFor(pool, key);
    std::stable_partition(components.begin(), components.end(), [&source](const AppStream::Component &component) {
        const QList<Offer> offers = offersOf(component);
        return !offers.isEmpty() && offers.first().source == source;
    });
    EntryTexts texts;
    for (const AppStream::Component &component : std::as_const(components)) {
        const QList<Offer> offers = offersOf(component);
        if (offers.isEmpty()) {
            continue;
        }
        // These describe one source, so the other one must not fill them in.
        if (offers.first().source == source) {
            fillGap(texts.version, offers.first().version);
            fillGap(texts.license, markup::line(component.projectLicense()));
        }
        fillGap(texts.name, markup::line(component.name()));
        fillGap(texts.summary, markup::line(component.summary()));
        fillGap(texts.icon, iconOf(component));
        fillGap(texts.developer, markup::line(component.developer().name()));
        fillGap(texts.homepage, component.url(AppStream::Component::UrlKindHomepage).toString());
        if (texts.description.isEmpty()) {
            texts.description = markup::blocks(component.description());
        }
        if (texts.screenshots.isEmpty()) {
            texts.screenshots = screenshotsOf(component);
        }
    }
    return texts;
}

} // namespace

Catalogue::Catalogue(QObject *parent)
    : Catalogue(Options{}, parent)
{
}

Catalogue::Catalogue(Options options, QObject *parent)
    : QObject(parent)
    , m_options(std::move(options))
    , m_state(std::make_shared<State>())
{
    m_thread.setMaxThreadCount(1);
}

Catalogue::~Catalogue()
{
    m_thread.clear();
    m_thread.waitForDone();
}

QFuture<CatalogueData> Catalogue::load()
{
    return QtConcurrent::run(&m_thread, [state = m_state, options = m_options] {
        auto pool = std::make_unique<AppStream::Pool>();
        AppStream::Pool::Flags flags = AppStream::Pool::FlagLoadOsCatalog;
        if (options.flatpak) {
            flags |= AppStream::Pool::FlagLoadFlatpak;
        }
        if (!options.directory.isEmpty()) {
            // Without the cache, so a changed folder is always noticed.
            pool->setLoadStdDataLocations(false);
            pool->resetExtraDataLocations();
            pool->addExtraDataLocation(options.directory, AppStream::Metadata::FormatStyleCatalog);
            flags |= AppStream::Pool::FlagIgnoreCacheAge;
        }
        pool->setFlags(flags);
        CatalogueData data;
        // Files with mistakes also make load() fail, while the others are there.
        const bool loaded = pool->load();
        data = readEntries(*pool);
        if (!loaded) {
            qCWarning(lcCatalogue) << "Reading the catalogue:" << pool->lastError();
            if (data.entries.isEmpty()) {
                data.error = pool->lastError();
            }
        }
        state->pool = std::move(pool);
        return data;
    });
}

QFuture<QStringList> Catalogue::search(const QString &text)
{
    return QtConcurrent::run(&m_thread, [state = m_state, text] {
        QStringList keys;
        if (!state->pool) {
            return keys;
        }
        const auto components = state->pool->search(text).toList();
        for (const AppStream::Component &component : components) {
            const QString key = applicationid::key(component.id());
            if (component.kind() == AppStream::Component::KindDesktopApp && !keys.contains(key)) {
                keys.append(key);
            }
        }
        return keys;
    });
}

QFuture<EntryTexts> Catalogue::texts(const QString &key, const QString &source)
{
    return QtConcurrent::run(&m_thread, [state = m_state, key, source] {
        return state->pool ? readTexts(*state->pool, key, source) : EntryTexts();
    });
}
