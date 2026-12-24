#include "jobtracker.h"

#include <QLoggingCategory>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <utility>

using namespace Qt::StringLiterals;

namespace
{

Q_LOGGING_CATEGORY(log, "nexus.updatecenter.jobs")

double validFraction(double fraction)
{
    return std::isfinite(fraction) && fraction >= 0 ? std::min(fraction, 1.0) : -1;
}

} // namespace

JobTracker::JobTracker(QObject *parent)
    : QObject(parent)
{
    m_grace.setSingleShot(true);
    m_grace.setInterval(3000);
    connect(&m_grace, &QTimer::timeout, this, &JobTracker::dropMissing);
}

JobTracker::Entry *JobTracker::find(const QString &id)
{
    const auto it = std::ranges::find_if(m_jobs, [&](const Entry &entry) { return entry.job.id == id; });
    return it == m_jobs.end() ? nullptr : &*it;
}

void JobTracker::setReady(bool ready)
{
    if (m_ready == ready) {
        return;
    }
    m_ready = ready;
    // A restarted service may use the same IDs again.
    m_ended.clear();
    m_lastList.reset();
    for (Entry &entry : m_jobs) {
        entry.missing = true;
    }
    if (ready && !m_jobs.isEmpty()) {
        m_grace.start();
    } else {
        m_grace.stop();
    }
    Q_EMIT changed();
}

void JobTracker::setJobs(const QVariantList &jobs)
{
    // Other properties change too, and an unchanged list must not put old
    // progress over what the signals said since.
    if (!m_ready || m_lastList == jobs) {
        return;
    }
    m_lastList = jobs;

    QStringList listed;
    for (const QVariant &value : jobs) {
        const QVariantMap map = value.toMap();
        const QString id = map.value(u"id"_s).toString();
        if (id.isEmpty()) {
            qCWarning(log) << "The service listed a job without an ID";
            continue;
        }
        listed.append(id);
        if (m_ended.contains(id)) {
            continue;
        }
        Entry *entry = find(id);
        if (entry == nullptr) {
            entry = &m_jobs.emplaceBack();
            entry->job.id = id;
        }
        if (entry->job.kind.isEmpty()) {
            entry->job.kind = map.value(u"kind"_s).toString();
        }
        entry->job.fraction = validFraction(map.value(u"fraction"_s, -1.0).toDouble());
        entry->job.stage = map.value(u"stage"_s).toString();
        entry->job.cancellable = map.value(u"cancellable"_s).toBool();
        entry->listed = true;
        entry->missing = false;
    }

    m_ended.removeIf([&](const QString &id) { return !listed.contains(id); });
    bool missing = false;
    for (Entry &entry : m_jobs) {
        entry.missing = entry.missing || (entry.listed && !listed.contains(entry.job.id));
        missing = missing || entry.missing;
    }
    if (!missing) {
        m_grace.stop();
    } else if (!m_grace.isActive()) {
        m_grace.start();
    }
    Q_EMIT changed();
}

void JobTracker::expect(const QString &kind)
{
    m_expecting = true;
    m_expectedKind = kind;
    Q_EMIT changed();
}

void JobTracker::accept(const QString &id)
{
    if (!m_expecting) {
        return;
    }
    const QString kind = std::exchange(m_expectedKind, {});
    m_expecting = false;
    if (id.isEmpty()) {
        qCWarning(log) << "The service returned no job ID";
        releaseHeld();
        Q_EMIT changed();
        Q_EMIT finished({kind, false, u"Failed"_s, u"The service returned no job ID."_s});
        return;
    }
    const auto held = std::ranges::find_if(m_held, [&](const Held &entry) { return entry.id == id; });
    if (held != m_held.end()) {
        held->result.kind = kind;
    } else {
        Entry *entry = find(id);
        if (entry == nullptr) {
            entry = &m_jobs.emplaceBack();
            entry->job.id = id;
        }
        entry->job.kind = kind;
        m_ownId = id;
    }
    releaseHeld();
    Q_EMIT changed();
}

void JobTracker::reject()
{
    m_expecting = false;
    m_expectedKind.clear();
    releaseHeld();
    Q_EMIT changed();
}

void JobTracker::progress(const QString &id, double fraction, const QString &stage)
{
    if (id.isEmpty() || m_ended.contains(id)) {
        return;
    }
    Entry *entry = find(id);
    if (entry == nullptr) {
        // Earlier than the reply and the property. Both can still add to it.
        entry = &m_jobs.emplaceBack();
        entry->job.id = id;
    }
    entry->job.fraction = validFraction(fraction);
    entry->job.stage = stage;
    Q_EMIT changed();
}

void JobTracker::finish(const QString &id, bool success, const QString &error, const QString &message)
{
    if (id.isEmpty() || m_ended.contains(id)) {
        return;
    }
    const Entry *entry = find(id);
    const JobResult result{entry != nullptr ? entry->job.kind : QString(), success, error.section(u'.', -1), message};
    if (m_expecting) {
        const bool known = std::ranges::any_of(m_held, [&](const Held &held) { return held.id == id; });
        if (!known) {
            m_held.append({id, result});
        }
        return;
    }
    complete(id, result);
    Q_EMIT changed();
}

void JobTracker::complete(const QString &id, const JobResult &result)
{
    m_jobs.removeIf([&](const Entry &entry) { return entry.job.id == id; });
    m_ended.append(id);
    if (m_ownId == id) {
        m_ownId.clear();
    }
    Q_EMIT finished(result);
}

void JobTracker::releaseHeld()
{
    const QList<Held> held = std::exchange(m_held, {});
    for (const Held &entry : held) {
        complete(entry.id, entry.result);
    }
}

void JobTracker::dropMissing()
{
    QList<Job> lost;
    m_jobs.removeIf([&](const Entry &entry) {
        if (entry.missing) {
            lost.append(entry.job);
        }
        return entry.missing;
    });
    for (const Job &job : std::as_const(lost)) {
        qCWarning(log) << "A job ended without a result:" << job.kind;
        if (m_ownId == job.id) {
            m_ownId.clear();
        }
        Q_EMIT finished({job.kind, false, u"Interrupted"_s, {}});
    }
    Q_EMIT changed();
}

std::optional<Job> JobTracker::current() const
{
    if (m_jobs.isEmpty()) {
        return std::nullopt;
    }
    const auto own = std::ranges::find_if(m_jobs, [&](const Entry &entry) { return entry.job.id == m_ownId; });
    return own != m_jobs.end() ? own->job : m_jobs.constFirst().job;
}
