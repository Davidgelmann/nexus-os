#include "flatpaksource.h"

#include "applicationid.h"
#include "markup.h"

#include <QJSValue>
#include <QLoggingCategory>
#include <QPromise>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>
#include <memory>
#include <utility>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcFlatpak, "nexus.store.flatpak")

namespace
{

constexpr uint searchLimit = 100;
constexpr qsizetype maximumEarlySignals = 200;

Outcome outcomeFor(const QString &error, const QString &message)
{
    using Error = Outcome::Error;
    static const QHash<QString, Error> known{
        {u"NotAuthorized"_s, Error::NotAuthorized}, {u"Busy"_s, Error::Busy},
        {u"Cancelled"_s, Error::Cancelled},         {u"NotFound"_s, Error::NotFound},
        {u"NotAvailable"_s, Error::NotAvailable},   {u"ServiceUnknown"_s, Error::NotAvailable},
    };
    const QString name = error.section(u'.', -1);
    if (name.isEmpty()) {
        return {};
    }
    Error kind = known.value(name, Error::Failed);
    if (kind == Error::Failed) {
        // The contract has no names for these, but they are what usually goes
        // wrong. The texts come from GLib, libcurl and Flatpak.
        const auto says = [&message](const char *text) {
            return message.contains(QLatin1StringView(text), Qt::CaseInsensitive);
        };
        if (says("no space left") || says("not enough disk space")) {
            kind = Error::NoSpace;
        } else if (says("could not resolve host") || says("network is unreachable") || says("could not connect") ||
                   says("couldn't connect")) {
            kind = Error::NoNetwork;
        }
    }
    return {.error = kind, .details = message, .packages = {}};
}

/// Stages are texts for logs, so the person gets one of ours.
QString stageText(const QString &stage, Operation::Kind kind)
{
    if (kind == Operation::Kind::Install && stage.contains("download"_L1, Qt::CaseInsensitive)) {
        return FlatpakSource::tr("Downloading");
    }
    switch (kind) {
    case Operation::Kind::Install:
        return FlatpakSource::tr("Installing");
    case Operation::Kind::Remove:
        return FlatpakSource::tr("Removing");
    default:
        return FlatpakSource::tr("Refreshing the catalogue");
    }
}

/// Names of the icon theme and absolute paths only. An address would contact a
/// server from a list.
QString safeIcon(const QString &icon)
{
    static const QRegularExpression name(uR"(\A[A-Za-z0-9_][A-Za-z0-9._+-]{0,254}\z)"_s);
    constexpr qsizetype maximumPath = 4096;
    const bool path = icon.startsWith(u'/') && !icon.startsWith("//"_L1) && icon.size() <= maximumPath;
    return path || name.match(icon).hasMatch() ? icon : QString();
}

QVariantList screenshotList(const QVariant &value)
{
    constexpr qsizetype maximum = 8;
    QVariantList list;
    const QStringList addresses = value.toStringList();
    for (const QString &address : addresses) {
        const QUrl url(address);
        if (url.isValid() && url.scheme() == "https"_L1 && !url.host().isEmpty() && list.size() < maximum) {
            list.append(QVariantMap{{u"thumbnail"_s, address}, {u"picture"_s, address}, {u"caption"_s, QString()}});
        }
    }
    return list;
}

/// Values that went through QML can be wrapped.
QVariant unwrapped(const QVariant &value)
{
    return value.metaType() == QMetaType::fromType<QJSValue>() ? value.value<QJSValue>().toVariant() : value;
}

template <typename Result>
QFuture<Result> finishedFuture(const Result &result)
{
    return QtFuture::makeReadyValueFuture(result);
}

} // namespace

QString FlatpakSource::flathub() const
{
    QString state = u"missing"_s;
    for (const QVariant &value : m_remotes) {
        const QVariantMap remote = value.toMap();
        const QString host = QUrl(remote.value(u"url"_s).toString()).host();
        if (host == "flathub.org"_L1 || host.endsWith(".flathub.org"_L1)) {
            if (remote.value(u"enabled"_s).toBool()) {
                return u"enabled"_s;
            }
            state = u"disabled"_s;
        }
    }
    return state;
}

void FlatpakSource::setService(bool answered, const QVariantMap &values)
{
    const State state = answered && unwrapped(values.value(u"Available"_s)).toBool() ? Ready : Unavailable;

    const QVariantList installed = unwrapped(values.value(u"Installed"_s)).toList();
    // The service also announces its jobs here, many times while one runs.
    const bool installedDiffers = installed != m_installedValues;
    if (installedDiffers) {
        readInstalled(installed);
    }
    const QVariantList remotes = unwrapped(values.value(u"Remotes"_s)).toList();
    if (remotes != m_remotes) {
        m_remotes = remotes;
        Q_EMIT remotesChanged();
    }
    if (state != m_state) {
        m_state = state;
        Q_EMIT stateChanged();
    }
    if (installedDiffers) {
        Q_EMIT installedChanged();
    }

    if (!answered) {
        // The service that ran these jobs is gone, and nobody will finish them.
        const QList<int> jobs = m_jobs.keys();
        for (const int job : jobs) {
            finish(job, {.error = Outcome::Error::NotAvailable, .details = {}, .packages = {}});
        }
    }
}

void FlatpakSource::readInstalled(const QVariantList &installed)
{
    m_installedValues = installed;
    m_installed.clear();
    m_refs.clear();
    for (const QVariant &value : installed) {
        const QVariantMap item = value.toMap();
        const QString id = item.value(u"id"_s).toString();
        if (item.value(u"kind"_s).toString() != "app"_L1 || !applicationid::isValid(id)) {
            continue;
        }
        const QString key = applicationid::key(id);
        m_refs.insert(key, item.value(u"ref"_s).toString());
        m_installed.insert(key, {.version = markup::line(item.value(u"version"_s).toString()),
                                 .bytes = item.value(u"installedBytes"_s).toULongLong(),
                                 .name = markup::line(item.value(u"name"_s).toString()),
                                 .summary = markup::line(item.value(u"summary"_s).toString()),
                                 .icon = safeIcon(item.value(u"icon"_s).toString())});
    }
}

void FlatpakSource::call(const QString &method, const QVariantList &arguments, const Answer &answer)
{
    const int number = ++m_lastCall;
    m_answers.insert(number, answer);
    Q_EMIT callRequested(number, method, arguments);
}

void FlatpakSource::reply(int call, const QVariant &result, const QString &error, const QString &message)
{
    if (const Answer answer = m_answers.take(call)) {
        if (!error.isEmpty()) {
            qCDebug(lcFlatpak) << "The service answered" << error << message;
        }
        answer(unwrapped(result), outcomeFor(error, message));
    }
}

void FlatpakSource::findDetails(const QStringList &ids, const Answer &answer)
{
    call(u"Details"_s, {ids.first()}, [this, ids, answer](const QVariant &result, const Outcome &outcome) {
        if (outcome.error == Outcome::Error::NotFound && ids.size() > 1) {
            findDetails(ids.mid(1), answer);
        } else {
            answer(result, outcome);
        }
    });
}

namespace
{

/// The service may know an application by the older form of its ID.
QStringList possibleIds(const Entry &entry)
{
    const Offer *offer = entry.offer(FlatpakSourceId);
    QStringList ids{offer != nullptr ? offer->handle : entry.key, entry.key, entry.key + ".desktop"_L1};
    ids.removeDuplicates();
    return ids;
}

} // namespace

QFuture<OfferDetails> FlatpakSource::details(const Entry &entry)
{
    OfferDetails known;
    known.installedBytes = m_installed.value(entry.key).bytes;
    if (m_state != Ready) {
        return finishedFuture(known);
    }
    auto promise = std::make_shared<QPromise<OfferDetails>>();
    promise->start();
    findDetails(possibleIds(entry), [promise, known](const QVariant &result, const Outcome &outcome) {
        OfferDetails details = known;
        if (outcome.error == Outcome::Error::None) {
            const QVariantMap map = result.toMap();
            const auto text = [&map](const char *name) { return map.value(QLatin1StringView(name)).toString(); };
            details.texts = {.name = markup::line(text("name")),
                             .summary = markup::line(text("summary")),
                             .icon = safeIcon(text("icon")),
                             .developer = markup::line(text("developer")),
                             .license = markup::line(text("license")),
                             .homepage = text("homepage"),
                             .version = markup::line(text("version")),
                             .description = markup::blocks(text("description")),
                             .screenshots = screenshotList(map.value(u"screenshots"_s))};
        }
        promise->addResult(details);
        promise->finish();
    });
    return promise->future();
}

QFuture<QList<Entry>> FlatpakSource::search(const QString &text)
{
    if (m_state != Ready) {
        return finishedFuture(QList<Entry>());
    }
    auto promise = std::make_shared<QPromise<QList<Entry>>>();
    promise->start();
    call(u"Search"_s, {text, searchLimit}, [promise](const QVariant &result, const Outcome & /*outcome*/) {
        QList<Entry> entries;
        const QVariantList found = result.toList();
        for (const QVariant &value : found) {
            const QVariantMap map = value.toMap();
            const QString id = map.value(u"id"_s).toString();
            if (!applicationid::isValid(id) || !map.value(u"ref"_s).toString().startsWith("app/"_L1)) {
                continue;
            }
            const QString key = applicationid::key(id);
            entries.append({.key = key,
                            .name = markup::line(map.value(u"name"_s).toString()),
                            .summary = markup::line(map.value(u"summary"_s).toString()),
                            .icon = safeIcon(map.value(u"icon"_s).toString()),
                            .developer = {},
                            .categories = {},
                            .desktopIds = {key + ".desktop"_L1},
                            .released = {},
                            .offers = {{.source = FlatpakSourceId, .handle = id, .version = {}}}});
        }
        promise->addResult(entries);
        promise->finish();
    });
    return promise->future();
}

QFuture<RemovalPlan> FlatpakSource::planRemoval(const Entry & /*entry*/)
{
    // Flatpak applications do not depend on each other.
    return finishedFuture(RemovalPlan());
}

void FlatpakSource::start(int job, const Operation &operation)
{
    m_jobs.insert(job, {.kind = operation.kind, .remoteId = {}, .cancelled = false});
    if (m_state != Ready) {
        finish(job, {.error = Outcome::Error::NotAvailable, .details = {}, .packages = {}});
        return;
    }
    switch (operation.kind) {
    case Operation::Kind::Install:
        install(job, operation.entry);
        break;
    case Operation::Kind::Remove: {
        const QString ref = m_refs.value(operation.entry.key);
        if (ref.isEmpty()) {
            finish(job, {.error = Outcome::Error::NotFound, .details = {}, .packages = {}});
        } else {
            startJob(job, u"Uninstall"_s, {ref, operation.deleteData});
        }
        break;
    }
    case Operation::Kind::Refresh:
        startJob(job, u"Refresh"_s, {});
        break;
    case Operation::Kind::AddFlathub:
        Q_EMIT progress(job, -1, tr("Adding Flathub"), false);
        call(u"EnableFlathub"_s, {},
             [this, job](const QVariant & /*result*/, const Outcome &outcome) { finish(job, outcome); });
        break;
    }
}

void FlatpakSource::install(int job, const Entry &entry)
{
    Q_EMIT progress(job, -1, tr("Preparing"), true);
    const QStringList ids = possibleIds(entry);
    findDetails(ids, [this, job, ids](const QVariant &result, const Outcome &outcome) {
        if (!m_jobs.contains(job)) {
            return;
        }
        if (m_jobs.value(job).cancelled) {
            finish(job, {.error = Outcome::Error::Cancelled, .details = {}, .packages = {}});
            return;
        }
        const QVariantMap details = result.toMap();
        const QString remote = details.value(u"remote"_s).toString();
        const QString ref = details.value(u"ref"_s).toString();
        if (outcome.error != Outcome::Error::None) {
            finish(job, outcome);
        } else if (remote.isEmpty() || ref.isEmpty()) {
            finish(job, {.error = Outcome::Error::NotFound, .details = {}, .packages = {}});
        } else if (!ref.startsWith("app/"_L1) || !ids.contains(ref.section(u'/', 1, 1))) {
            // Never install anything but the application on the page.
            qCWarning(lcFlatpak) << "The service offered" << ref << "for" << ids;
            finish(job, {.error = Outcome::Error::NotFound, .details = {}, .packages = {}});
        } else {
            startJob(job, u"Install"_s, {remote, ref});
        }
    });
}

void FlatpakSource::startJob(int job, const QString &method, const QVariantList &arguments)
{
    Q_EMIT progress(job, -1, stageText({}, m_jobs.value(job).kind), true);
    ++m_unnamedJobs;
    call(method, arguments, [this, job](const QVariant &result, const Outcome &outcome) {
        --m_unnamedJobs;
        const QList<Signal> early = m_early;
        if (m_unnamedJobs == 0) {
            m_early.clear();
        }
        const auto running = m_jobs.find(job);
        if (running == m_jobs.end()) {
            return;
        }
        if (outcome.error != Outcome::Error::None) {
            finish(job, outcome);
            return;
        }
        running->remoteId = result.toString();
        if (running->remoteId.isEmpty()) {
            finish(job, {.error = Outcome::Error::Failed, .details = {}, .packages = {}});
            return;
        }
        if (running->cancelled) {
            running->cancelled = false;
            cancel(job);
        }
        const QString name = running->remoteId;
        for (const Signal &signal : early) {
            if (signal.arguments.value(0).toString() == name && m_jobs.contains(job)) {
                handle(job, signal);
            }
        }
    });
}

void FlatpakSource::cancel(int job)
{
    const auto running = m_jobs.find(job);
    if (running == m_jobs.end() || running->cancelled) {
        return;
    }
    running->cancelled = true;
    if (!running->remoteId.isEmpty()) {
        call(u"CancelJob"_s, {running->remoteId}, [this, job](const QVariant & /*result*/, const Outcome &outcome) {
            if (outcome.error != Outcome::Error::None && m_jobs.contains(job)) {
                qCWarning(lcFlatpak) << "Cancelling did not work:" << outcome.details;
                m_jobs[job].cancelled = false;
                // The queue says "Cancelling" until it hears something else.
                Q_EMIT progress(job, -1, stageText({}, m_jobs.value(job).kind), true);
            }
        });
    }
}

int FlatpakSource::jobFor(const QString &remoteId) const
{
    for (auto job = m_jobs.cbegin(); job != m_jobs.cend(); ++job) {
        if (!remoteId.isEmpty() && job->remoteId == remoteId) {
            return job.key();
        }
    }
    return -1;
}

void FlatpakSource::notified(const QString &name, const QJSValue &arguments)
{
    receive(name, arguments.toVariant().toList());
}

void FlatpakSource::receive(const QString &signal, const QVariantList &arguments)
{
    if (const int job = jobFor(arguments.value(0).toString()); job >= 0) {
        handle(job, {.name = signal, .arguments = arguments});
    } else if (m_unnamedJobs > 0) {
        // The last signal of a job matters more than its first ones.
        if (m_early.size() >= maximumEarlySignals) {
            m_early.removeFirst();
        }
        m_early.append({.name = signal, .arguments = arguments});
    }
}

void FlatpakSource::handle(int job, const Signal &signal)
{
    if (signal.name == "JobProgress"_L1) {
        if (m_jobs.value(job).cancelled) {
            // The queue says "Cancelling" until the job ends.
            return;
        }
        const double fraction = signal.arguments.value(1).toDouble();
        Q_EMIT progress(job, fraction < 0 ? -1 : std::min(fraction, 1.0),
                        stageText(signal.arguments.value(2).toString(), m_jobs.value(job).kind), true);
    } else if (signal.name == "JobFinished"_L1) {
        Outcome outcome;
        if (!signal.arguments.value(1).toBool()) {
            const QString error = signal.arguments.value(2).toString();
            outcome = outcomeFor(error.isEmpty() ? u"Failed"_s : error, signal.arguments.value(3).toString());
        }
        finish(job, outcome);
    }
}

void FlatpakSource::finish(int job, const Outcome &outcome)
{
    if (m_jobs.remove(job) > 0) {
        Q_EMIT finished(job, outcome);
    }
}
