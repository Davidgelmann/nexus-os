#include "store.h"

#include "applicationid.h"
#include "aptsource.h"

#include <QCollator>
#include <QLoggingCategory>

#include <algorithm>
#include <chrono>
#include <utility>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcStore, "nexus.store")

namespace
{

constexpr qsizetype recentCount = 12;

std::function<Store::Parts()> &partsFactory()
{
    static std::function<Store::Parts()> factory;
    return factory;
}

Store::Parts defaultParts()
{
    if (partsFactory()) {
        return partsFactory()();
    }
    Store::Parts parts;
    parts.catalogue = std::make_unique<Catalogue>();
    parts.sources.push_back(std::make_unique<FlatpakSource>());
    parts.sources.push_back(std::make_unique<AptSource>());
    return parts;
}

QStringList sortedByName(const QList<const Entry *> &entries)
{
    QList<const Entry *> sorted = entries;
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true);
    std::stable_sort(sorted.begin(), sorted.end(), [&collator](const Entry *left, const Entry *right) {
        const int order = collator.compare(left->name, right->name);
        return order != 0 ? order < 0 : left->key < right->key;
    });
    QStringList keys;
    keys.reserve(sorted.size());
    for (const Entry *entry : std::as_const(sorted)) {
        keys.append(entry->key);
    }
    return keys;
}

} // namespace

void Store::setPartsFactory(const std::function<Parts()> &factory)
{
    partsFactory() = factory;
}

Store::Store(QObject *parent)
    : Store(defaultParts(), parent)
{
}

Store::Store(Parts parts, QObject *parent)
    : QObject(parent)
    , m_parts(std::move(parts))
    , m_jobs(new JobQueue(this))
    , m_recent(new ApplicationModel(this, this))
    , m_categoryResults(new ApplicationModel(this, this))
    , m_searchResults(new ApplicationModel(this, this))
    , m_installedModel(new ApplicationModel(this, this))
{
    for (const auto &source : m_parts.sources) {
        m_jobs->addSource(source.get());
        connect(source.get(), &SourceBackend::stateChanged, this, [this] {
            Q_EMIT sourcesChanged();
            // A source that has just appeared can know more.
            if (!m_searchText.isEmpty()) {
                runSearch();
            }
            answerRequest();
        });
        connect(source.get(), &SourceBackend::installedChanged, this, &Store::rebuild);
    }
    connect(m_jobs, &JobQueue::jobChanged, this, [this](const QString &key) {
        if (key.isEmpty()) {
            Q_EMIT refreshingChanged();
            return;
        }
        for (ApplicationModel *model : {m_recent, m_categoryResults, m_searchResults, m_installedModel}) {
            model->refresh(key);
        }
    });
    connect(m_jobs, &JobQueue::jobFinished, this, &Store::onJobFinished);
    m_searchDelay.setSingleShot(true);
    m_searchDelay.setInterval(std::chrono::milliseconds(200));
    connect(&m_searchDelay, &QTimer::timeout, this, &Store::runSearch);
    readCatalogue();
}

Store::~Store()
{
    // The sources go before this object's own members.
    for (const auto &source : m_parts.sources) {
        source->disconnect(this);
        source->disconnect(m_jobs);
    }
}

void Store::readCatalogue()
{
    if (m_loading) {
        m_readAgain = true;
        return;
    }
    m_loading = true;
    Q_EMIT catalogueChanged();
    m_parts.catalogue->load().then(this, [this](const CatalogueData &data) {
        m_data = data;
        m_loading = false;
        m_loadedOnce = true;
        m_catalogueCount = int(data.entries.size());
        const auto offeredBy = [&data](QLatin1StringView source) {
            return int(std::count_if(data.entries.cbegin(), data.entries.cend(),
                                     [source](const Entry &entry) { return entry.offer(source) != nullptr; }));
        };
        m_ubuntuCount = offeredBy(UbuntuSourceId);
        m_flatpakCount = offeredBy(FlatpakSourceId);
        rebuild();
        Q_EMIT catalogueChanged();
        if (!m_searchText.isEmpty()) {
            runSearch();
        }
        answerRequest();
        if (std::exchange(m_readAgain, false)) {
            readCatalogue();
        }
    });
}

void Store::rebuild()
{
    m_entries.clear();
    m_entries.reserve(m_data.entries.size());
    for (const Entry &entry : std::as_const(m_data.entries)) {
        m_entries.insert(entry.key, entry);
    }
    for (const Entry &found : std::as_const(m_found)) {
        auto known = m_entries.find(found.key);
        if (known == m_entries.end()) {
            m_entries.insert(found.key, found);
            continue;
        }
        for (const Offer &offer : found.offers) {
            if (known->offer(offer.source) == nullptr) {
                known->offers.append(offer);
            }
        }
    }
    // Installed Flatpak applications whose remote is gone or not refreshed yet.
    if (const SourceBackend *flatpakSource = source(FlatpakSourceId)) {
        const auto applications = flatpakSource->installed();
        for (auto it = applications.cbegin(); it != applications.cend(); ++it) {
            auto known = m_entries.find(it.key());
            if (known == m_entries.end()) {
                Entry entry;
                entry.key = it.key();
                entry.name = it->name.isEmpty() ? it.key() : it->name;
                entry.summary = it->summary;
                entry.icon = it->icon;
                known = m_entries.insert(it.key(), entry);
            }
            if (known->offer(FlatpakSourceId) == nullptr) {
                known->offers.prepend({.source = FlatpakSourceId, .handle = it.key(), .version = it->version});
            }
            const QString desktopId = it.key() + ".desktop"_L1;
            if (!known->desktopIds.contains(desktopId)) {
                known->desktopIds.append(desktopId);
            }
        }
    }

    QList<const Entry *> installedEntries;
    QList<const Entry *> releases;
    for (const Entry &entry : std::as_const(m_entries)) {
        if (!installedSources(entry.key).isEmpty()) {
            installedEntries.append(&entry);
        }
        if (entry.released.isValid()) {
            releases.append(&entry);
        }
    }
    m_installedModel->setKeys(sortedByName(installedEntries));

    const auto shown = std::min(recentCount, releases.size());
    std::partial_sort(releases.begin(), releases.begin() + shown, releases.end(),
                      [](const Entry *left, const Entry *right) {
                          return left->released != right->released ? left->released > right->released
                                                                   : left->key < right->key;
                      });
    QStringList recentKeys;
    for (const Entry *entry : releases.first(shown)) {
        recentKeys.append(entry->key);
    }
    m_recent->setKeys(recentKeys);

    if (!m_category.isEmpty()) {
        showCategory(m_category);
    }
    m_searchResults->setKeys(m_searchResults->keys());
    Q_EMIT entriesChanged();
    Q_EMIT installedChanged();
}

QVariantList Store::categories() const
{
    QVariantList list;
    for (const CategoryInfo &category : m_data.categories) {
        list.append(QVariantMap{{u"id"_s, category.id},
                                {u"name"_s, category.name},
                                {u"icon"_s, category.icon},
                                {u"count"_s, category.count}});
    }
    return list;
}

const Entry *Store::entry(const QString &key) const
{
    const auto found = m_entries.constFind(key);
    return found == m_entries.cend() ? nullptr : &*found;
}

SourceBackend *Store::source(QAnyStringView id) const
{
    for (const auto &source : m_parts.sources) {
        if (source->id() == id) {
            return source.get();
        }
    }
    return nullptr;
}

FlatpakSource *Store::flatpak() const
{
    return qobject_cast<FlatpakSource *>(source(FlatpakSourceId));
}

bool Store::flatpakReady() const
{
    const SourceBackend *backend = source(FlatpakSourceId);
    return backend != nullptr && backend->state() == SourceBackend::Ready;
}

bool Store::ubuntuReady() const
{
    const SourceBackend *backend = source(UbuntuSourceId);
    return backend != nullptr && backend->state() == SourceBackend::Ready;
}

bool Store::checkingSources() const
{
    return std::all_of(m_parts.sources.cbegin(), m_parts.sources.cend(),
                       [](const auto &source) { return source->state() == SourceBackend::Checking; });
}

QStringList Store::installedSources(const QString &key) const
{
    QStringList sources;
    if (const Entry *found = entry(key)) {
        for (const Offer &offer : found->offers) {
            const SourceBackend *backend = source(offer.source);
            // Flatpak IDs are compared without ".desktop".
            const QString handle = offer.source == FlatpakSourceId ? key : offer.handle;
            if (backend != nullptr && backend->installed().contains(handle)) {
                sources.append(offer.source);
            }
        }
    }
    return sources;
}

QString Store::sourceText(const Entry &entry) const
{
    const bool flatpakOffer = entry.offer(FlatpakSourceId) != nullptr;
    const bool ubuntuOffer = entry.offer(UbuntuSourceId) != nullptr;
    return flatpakOffer && ubuntuOffer ? tr("Flatpak or Ubuntu") : flatpakOffer ? tr("Flatpak") : tr("Ubuntu");
}

void Store::showCategory(const QString &id)
{
    m_category = id;
    QList<const Entry *> members;
    for (const Entry &entry : std::as_const(m_entries)) {
        if (entry.categories.contains(id)) {
            members.append(&entry);
        }
    }
    m_categoryResults->setKeys(sortedByName(members));
}

void Store::setSearchText(const QString &text)
{
    const QString wanted = text.simplified().left(200);
    if (wanted == m_searchText) {
        return;
    }
    m_searchText = wanted;
    m_searching = !wanted.isEmpty();
    if (wanted.isEmpty()) {
        m_searchDelay.stop();
        m_searchResults->setKeys({});
    } else {
        m_searchDelay.start();
    }
    Q_EMIT searchChanged();
}

void Store::runSearch()
{
    const QString text = m_searchText;
    if (text.isEmpty()) {
        return;
    }
    m_parts.catalogue->search(text).then(this, [this, text](const QStringList &keys) {
        if (text != m_searchText) {
            return;
        }
        showResults(text, keys);
        // The service only adds what the catalogue on disk does not have.
        for (const auto &source : m_parts.sources) {
            source->search(text).then(this, [this, text, keys](const QList<Entry> &found) {
                addFound(found);
                if (text == m_searchText && !found.isEmpty()) {
                    QStringList all = m_searchResults->keys();
                    for (const Entry &entry : found) {
                        if (!all.contains(entry.key)) {
                            all.append(entry.key);
                        }
                    }
                    m_searchResults->setKeys(all);
                }
            });
        }
    });
}

void Store::showResults(const QString &text, const QStringList &keys)
{
    // AppStream skips very short words, so names are compared here as well.
    // Names that match come first: people mostly search for a name.
    QStringList exact;
    QStringList starting;
    QStringList containing;
    QList<const Entry *> named;
    for (const Entry &entry : std::as_const(m_entries)) {
        if (entry.name.contains(text, Qt::CaseInsensitive)) {
            named.append(&entry);
        }
    }
    const QStringList sorted = sortedByName(named);
    for (const QString &key : sorted) {
        const QString name = m_entries.value(key).name;
        if (name.compare(text, Qt::CaseInsensitive) == 0) {
            exact.append(key);
        } else if (name.startsWith(text, Qt::CaseInsensitive)) {
            starting.append(key);
        } else {
            containing.append(key);
        }
    }
    QStringList results = exact + starting + containing + keys;
    results.removeDuplicates();
    m_searchResults->setKeys(results);
    m_searching = false;
    Q_EMIT searchChanged();
}

void Store::addFound(const QList<Entry> &entries)
{
    bool added = false;
    for (const Entry &entry : entries) {
        const Entry *known = this->entry(entry.key);
        if (known == nullptr || known->offer(entry.offers.first().source) == nullptr) {
            m_found.insert(entry.key, entry);
            added = true;
        }
    }
    if (added) {
        rebuild();
    }
}

void Store::install(const QString &key, const QString &source)
{
    const Entry *found = entry(key);
    SourceBackend *backend = this->source(source);
    if (found == nullptr || backend == nullptr || found->offer(source) == nullptr) {
        qCWarning(lcStore) << "Cannot install" << key << "from" << source;
        return;
    }
    Operation operation;
    operation.entry = *found;
    m_jobs->add(backend, operation);
}

void Store::remove(const QString &key, const QString &source, const QStringList &confirmed, bool deleteData)
{
    const Entry *found = entry(key);
    SourceBackend *backend = this->source(source);
    if (found == nullptr || backend == nullptr || !installedSources(key).contains(source)) {
        qCWarning(lcStore) << "Cannot remove" << key << "from" << source;
        return;
    }
    Operation operation;
    operation.kind = Operation::Kind::Remove;
    operation.entry = *found;
    operation.confirmed = confirmed;
    operation.deleteData = deleteData;
    m_jobs->add(backend, operation);
}

void Store::refresh(const QString &source)
{
    Operation operation;
    operation.kind = Operation::Kind::Refresh;
    for (const auto &backend : m_parts.sources) {
        if (backend->state() == SourceBackend::Ready && (source.isEmpty() || backend->id() == source)) {
            m_jobs->add(backend.get(), operation);
        }
    }
}

void Store::enableFlathub()
{
    if (SourceBackend *backend = source(FlatpakSourceId)) {
        Operation operation;
        operation.kind = Operation::Kind::AddFlathub;
        m_jobs->add(backend, operation);
    }
}

bool Store::refreshing() const
{
    return std::any_of(m_parts.sources.cbegin(), m_parts.sources.cend(), [this](const auto &source) {
        return m_jobs->isActive(Operation::Kind::Refresh, source.get()) ||
               m_jobs->isActive(Operation::Kind::AddFlathub, source.get());
    });
}

void Store::onJobFinished(const Operation &operation, const Outcome &outcome)
{
    if (outcome.error != Outcome::Error::None) {
        return;
    }
    if (operation.kind == Operation::Kind::AddFlathub) {
        // A new remote has no applications before its catalogue is there.
        refresh(FlatpakSourceId);
    } else if (operation.kind == Operation::Kind::Refresh) {
        m_found.clear();
        readCatalogue();
    }
}

void Store::openRequest(const QString &text)
{
    const QString key = applicationid::fromRequest(text);
    if (key.isEmpty()) {
        qCWarning(lcStore) << "Not an application:" << text.left(200);
        Q_EMIT requestFailed(tr("The address does not name an application."));
        return;
    }
    m_request = key;
    answerRequest();
}

void Store::answerRequest()
{
    if (m_request.isEmpty() || !m_loadedOnce) {
        return;
    }
    if (entry(m_request) != nullptr) {
        Q_EMIT openApplication(std::exchange(m_request, {}));
        return;
    }
    SourceBackend *backend = source(FlatpakSourceId);
    if (backend != nullptr && backend->state() == SourceBackend::Checking) {
        return;
    }
    // The service can have a remote's data that is not on disk here.
    const QString key = std::exchange(m_request, {});
    const QFuture<QList<Entry>> search =
        backend != nullptr ? backend->search(key) : QtFuture::makeReadyValueFuture(QList<Entry>());
    QFuture<QList<Entry>>(search).then(this, [this, key](const QList<Entry> &found) {
        addFound(found);
        if (entry(key) != nullptr) {
            Q_EMIT openApplication(key);
        } else {
            Q_EMIT requestFailed(tr("No source has the application \"%1\".").arg(key));
        }
    });
}
