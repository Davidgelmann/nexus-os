#include "applicationdetails.h"

#include <QLocale>
#include <QUrl>

using namespace Qt::StringLiterals;

void ApplicationDetails::setStore(Store *store)
{
    if (m_store == store) {
        return;
    }
    m_store = store;
    if (store != nullptr) {
        connect(store, &Store::entriesChanged, this, &ApplicationDetails::readEntry);
        connect(store, &Store::sourcesChanged, this, [this] {
            if (m_key.isEmpty()) {
                return;
            }
            // The better source can be the one that answered last.
            if (!m_chosen && job() == 0) {
                m_source.clear();
                chooseSource();
            }
            m_installed = installed();
            load();
            Q_EMIT changed();
        });
        connect(store->jobs(), &JobQueue::jobChanged, this, [this](const QString &key) {
            if (key == m_key) {
                Q_EMIT jobChanged();
            }
        });
    }
    Q_EMIT storeChanged();
    if (!m_key.isEmpty()) {
        readEntry();
        load();
    }
}

void ApplicationDetails::setKey(const QString &key)
{
    if (m_key == key) {
        return;
    }
    m_key = key;
    m_source.clear();
    m_chosen = false;
    m_entry = {};
    m_texts = {};
    m_details = {};
    m_plan = {};
    m_planning = false;
    ++m_planQuestion;
    if (m_store != nullptr) {
        readEntry();
        load();
    }
    Q_EMIT keyChanged();
    Q_EMIT changed();
    Q_EMIT jobChanged();
    Q_EMIT planChanged();
}

void ApplicationDetails::readEntry()
{
    if (m_store == nullptr || m_key.isEmpty()) {
        return;
    }
    const Entry *entry = m_store->entry(m_key);
    m_known = entry != nullptr;
    if (entry != nullptr) {
        // Kept if it is gone: the last copy of an application was removed.
        m_entry = *entry;
    }
    const QString before = m_source;
    chooseSource();
    const bool installedNow = installed();
    if (m_source != before || installedNow != m_installed) {
        // Sizes and versions depend on both.
        m_installed = installedNow;
        load();
    }
    Q_EMIT changed();
}

void ApplicationDetails::chooseSource()
{
    if (m_entry.offer(m_source) != nullptr) {
        return;
    }
    const QStringList installedFrom = m_store->installedSources(m_key);
    if (!installedFrom.isEmpty()) {
        m_source = installedFrom.first();
    } else if (m_entry.offer(FlatpakSourceId) != nullptr &&
               (m_store->flatpakReady() || m_entry.offer(UbuntuSourceId) == nullptr)) {
        m_source = FlatpakSourceId;
    } else {
        m_source = m_entry.offers.isEmpty() ? QString() : m_entry.offers.first().source;
        if (m_entry.offer(UbuntuSourceId) != nullptr) {
            m_source = UbuntuSourceId;
        }
    }
}

void ApplicationDetails::setSource(const QString &source)
{
    if (source == m_source || m_entry.offer(source) == nullptr) {
        return;
    }
    m_source = source;
    m_chosen = true;
    m_installed = installed();
    load();
    Q_EMIT changed();
}

void ApplicationDetails::load()
{
    const int question = ++m_question;
    if (m_source.isEmpty() || m_store == nullptr) {
        return;
    }
    m_loading = true;
    m_details = {};
    // The catalogue on disk answers first, then the source fills the gaps.
    m_store->catalogue()->texts(m_key, m_source).then(this, [this, question](const EntryTexts &texts) {
        if (question != m_question) {
            return;
        }
        m_texts = texts;
        Q_EMIT changed();
        SourceBackend *backend = m_store->source(m_source);
        if (backend == nullptr) {
            m_loading = false;
            Q_EMIT changed();
            return;
        }
        backend->details(m_entry).then(this, [this, question](const OfferDetails &details) {
            if (question != m_question) {
                return;
            }
            m_details = details;
            m_loading = false;
            combine(details.texts);
            Q_EMIT changed();
        });
    });
}

void ApplicationDetails::combine(const EntryTexts &extra)
{
    const auto fill = [](QString &target, const QString &value) {
        if (target.isEmpty()) {
            target = value;
        }
    };
    fill(m_texts.developer, extra.developer);
    fill(m_texts.license, extra.license);
    fill(m_texts.homepage, extra.homepage);
    // The source knows best which version it has.
    if (!extra.version.isEmpty()) {
        m_texts.version = extra.version;
    }
    if (m_texts.description.isEmpty()) {
        m_texts.description = extra.description;
    }
    if (m_texts.screenshots.isEmpty()) {
        m_texts.screenshots = extra.screenshots;
    }
}

QString ApplicationDetails::homepage() const
{
    const QUrl url(m_texts.homepage);
    const bool web = url.scheme() == "https"_L1 || url.scheme() == "http"_L1;
    // A name before the host, as in "https://kde.org@other.example", only
    // serves to deceive.
    return web && !url.host().isEmpty() && url.userInfo().isEmpty() ? url.toString(QUrl::FullyEncoded) : QString();
}

QString ApplicationDetails::homepageHost() const
{
    return QUrl(homepage()).host();
}

QString ApplicationDetails::screenshotHost() const
{
    return QUrl(m_texts.screenshots.value(0).toMap().value(u"thumbnail"_s).toString()).host();
}

QString ApplicationDetails::license() const
{
    // The rest of such a name is an address.
    return m_texts.license.startsWith("LicenseRef-proprietary"_L1) ? tr("Proprietary") : m_texts.license;
}

QString ApplicationDetails::version() const
{
    const SourceBackend *backend = m_store != nullptr ? m_store->source(m_source) : nullptr;
    const Offer *offer = m_entry.offer(m_source);
    if (backend != nullptr && offer != nullptr) {
        const QString handle = m_source == FlatpakSourceId ? m_key : offer->handle;
        const QString installedVersion = backend->installed().value(handle).version;
        if (!installedVersion.isEmpty()) {
            return installedVersion;
        }
    }
    return m_texts.version;
}

QString ApplicationDetails::released() const
{
    return m_entry.released.isValid() ? QLocale().toString(m_entry.released.date(), QLocale::ShortFormat) : QString();
}

QStringList ApplicationDetails::sources() const
{
    QStringList ids;
    for (const QLatin1StringView id : {FlatpakSourceId, UbuntuSourceId}) {
        if (m_entry.offer(id) != nullptr) {
            ids.append(id);
        }
    }
    return ids;
}

bool ApplicationDetails::sourceReady() const
{
    const SourceBackend *backend = m_store != nullptr ? m_store->source(m_source) : nullptr;
    return backend != nullptr && backend->state() == SourceBackend::Ready;
}

bool ApplicationDetails::installed() const
{
    return m_store != nullptr && m_store->installedSources(m_key).contains(m_source);
}

QString ApplicationDetails::desktopId() const
{
    // Flatpak names the file after its ID. Ubuntu's can have any name.
    const QString own = m_key + ".desktop"_L1;
    if (m_source == FlatpakSourceId || m_entry.desktopIds.isEmpty() || m_entry.desktopIds.contains(own)) {
        return own;
    }
    return m_entry.desktopIds.first();
}

int ApplicationDetails::job() const
{
    const JobQueue::Job *job = m_store != nullptr ? m_store->jobs()->activeJob(m_key) : nullptr;
    return job != nullptr ? job->id : 0;
}

double ApplicationDetails::jobFraction() const
{
    const JobQueue::Job *job = m_store != nullptr ? m_store->jobs()->activeJob(m_key) : nullptr;
    return job != nullptr ? job->fraction : -1;
}

QString ApplicationDetails::jobStage() const
{
    const JobQueue::Job *job = m_store != nullptr ? m_store->jobs()->activeJob(m_key) : nullptr;
    return job != nullptr ? job->stage : QString();
}

bool ApplicationDetails::jobCancellable() const
{
    const JobQueue::Job *job = m_store != nullptr ? m_store->jobs()->activeJob(m_key) : nullptr;
    return job != nullptr && job->cancellable;
}

void ApplicationDetails::planRemoval()
{
    SourceBackend *backend = m_store != nullptr ? m_store->source(m_source) : nullptr;
    if (backend == nullptr) {
        return;
    }
    const int question = ++m_planQuestion;
    m_plan = {};
    m_planning = true;
    Q_EMIT planChanged();
    backend->planRemoval(m_entry).then(this, [this, question](const RemovalPlan &plan) {
        if (question != m_planQuestion) {
            return;
        }
        m_plan = plan;
        m_planning = false;
        Q_EMIT planChanged();
    });
}

QString ApplicationDetails::planError() const
{
    Operation operation;
    operation.kind = Operation::Kind::Remove;
    operation.entry = m_entry;
    return describe(m_plan.outcome, operation);
}
