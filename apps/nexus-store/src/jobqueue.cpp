#include "jobqueue.h"

#include <QTimer>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{

QString titleOf(const JobQueue::Job &job)
{
    const QString name = job.operation.entry.name;
    const bool done = job.state == JobQueue::Done;
    switch (job.operation.kind) {
    case Operation::Kind::Install:
        return done ? JobQueue::tr("%1 is installed").arg(name) : JobQueue::tr("Install %1").arg(name);
    case Operation::Kind::Remove:
        return done ? JobQueue::tr("%1 was removed").arg(name) : JobQueue::tr("Remove %1").arg(name);
    case Operation::Kind::Refresh:
        if (job.source->id() == FlatpakSourceId) {
            return done ? JobQueue::tr("Flatpak catalogue is up to date") : JobQueue::tr("Refresh Flatpak catalogue");
        }
        return done ? JobQueue::tr("Ubuntu catalogue is up to date") : JobQueue::tr("Refresh Ubuntu catalogue");
    case Operation::Kind::AddFlathub:
        return done ? JobQueue::tr("Flathub was added") : JobQueue::tr("Add Flathub");
    }
    return {};
}

bool isActiveState(JobQueue::State state)
{
    return state == JobQueue::Waiting || state == JobQueue::Running;
}

} // namespace

void JobQueue::addSource(SourceBackend *source)
{
    connect(source, &SourceBackend::progress, this, &JobQueue::onProgress);
    connect(source, &SourceBackend::finished, this, &JobQueue::onFinished);
}

qsizetype JobQueue::rowOf(int job) const
{
    const auto found =
        std::find_if(m_jobs.cbegin(), m_jobs.cend(), [job](const Job &other) { return other.id == job; });
    return found == m_jobs.cend() ? -1 : found - m_jobs.cbegin();
}

const JobQueue::Job *JobQueue::activeJob(const QString &key) const
{
    const auto found = std::find_if(m_jobs.cbegin(), m_jobs.cend(), [&key](const Job &job) {
        return !key.isEmpty() && isActiveState(job.state) && job.operation.entry.key == key;
    });
    return found == m_jobs.cend() ? nullptr : &*found;
}

bool JobQueue::isActive(Operation::Kind kind, const SourceBackend *source) const
{
    return std::any_of(m_jobs.cbegin(), m_jobs.cend(), [kind, source](const Job &job) {
        return isActiveState(job.state) && job.source == source && job.operation.kind == kind;
    });
}

int JobQueue::add(SourceBackend *source, const Operation &operation)
{
    const QString key = operation.entry.key;
    if (key.isEmpty() ? isActive(operation.kind, source) : activeJob(key) != nullptr) {
        return 0;
    }
    // An old failure of the same thing is out of date now.
    for (qsizetype row = m_jobs.size() - 1; row >= 0; --row) {
        const Job &old = m_jobs.at(row);
        if (!isActiveState(old.state) && old.source == source && old.operation.entry.key == key &&
            (!key.isEmpty() || old.operation.kind == operation.kind)) {
            take(row);
        }
    }
    Job job;
    job.id = ++m_lastJob;
    job.operation = operation;
    job.source = source;
    job.stage = tr("Waiting");
    beginInsertRows({}, count(), count());
    m_jobs.append(job);
    endInsertRows();
    Q_EMIT countChanged();
    Q_EMIT jobChanged(key);
    startNext(source);
    return job.id;
}

void JobQueue::startNext(const SourceBackend *source)
{
    qsizetype next = -1;
    for (qsizetype row = m_jobs.size() - 1; row >= 0; --row) {
        if (m_jobs.at(row).source != source) {
            continue;
        }
        if (m_jobs.at(row).state == Running) {
            return;
        }
        if (m_jobs.at(row).state == Waiting) {
            next = row;
        }
    }
    if (next < 0) {
        return;
    }
    Job &job = m_jobs[next];
    job.state = Running;
    changed(next);
    // The source can finish at once, which changes the list.
    const Job started = m_jobs.at(next);
    started.source->start(started.id, started.operation);
}

void JobQueue::cancel(int job)
{
    const qsizetype row = rowOf(job);
    if (row < 0) {
        return;
    }
    if (m_jobs.at(row).state == Waiting) {
        const QString key = m_jobs.at(row).operation.entry.key;
        take(row);
        Q_EMIT jobChanged(key);
    } else if (m_jobs.at(row).state == Running && m_jobs.at(row).cancellable) {
        m_jobs[row].cancellable = false;
        m_jobs[row].stage = tr("Cancelling");
        changed(row);
        m_jobs.at(row).source->cancel(job);
    }
}

void JobQueue::dismiss(int job)
{
    const qsizetype row = rowOf(job);
    if (row >= 0 && !isActiveState(m_jobs.at(row).state)) {
        take(row);
    }
}

void JobQueue::onProgress(int job, double fraction, const QString &stage, bool cancellable)
{
    const qsizetype row = rowOf(job);
    if (row < 0 || m_jobs.at(row).state != Running) {
        return;
    }
    m_jobs[row].fraction = fraction;
    m_jobs[row].stage = stage;
    m_jobs[row].cancellable = cancellable;
    changed(row);
}

void JobQueue::onFinished(int job, const Outcome &outcome)
{
    const qsizetype row = rowOf(job);
    if (row < 0) {
        return;
    }
    const SourceBackend *source = m_jobs.at(row).source;
    const Operation operation = m_jobs.at(row).operation;
    if (outcome.error == Outcome::Error::Cancelled) {
        take(row);
        Q_EMIT jobChanged(operation.entry.key);
    } else {
        Job &ended = m_jobs[row];
        ended.state = outcome.error == Outcome::Error::None ? Done : Failed;
        ended.error = describe(outcome, operation);
        ended.reason = outcome.error;
        ended.stage.clear();
        ended.cancellable = false;
        changed(row);
        if (outcome.error == Outcome::Error::None) {
            QTimer::singleShot(m_displayTime, this, [this, job] { dismiss(job); });
        }
    }
    Q_EMIT jobFinished(operation, outcome);
    startNext(source);
}

void JobQueue::changed(qsizetype row)
{
    const QModelIndex cell = index(int(row));
    Q_EMIT dataChanged(cell, cell);
    Q_EMIT jobChanged(m_jobs.at(row).operation.entry.key);
}

void JobQueue::take(qsizetype row)
{
    beginRemoveRows({}, int(row), int(row));
    m_jobs.removeAt(row);
    endRemoveRows();
    Q_EMIT countChanged();
}

int JobQueue::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant JobQueue::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Job &job = m_jobs.at(index.row());
    switch (role) {
    case JobRole:
        return job.id;
    case Qt::DisplayRole:
    case TitleRole:
        return titleOf(job);
    case IconRole:
        return job.operation.entry.key.isEmpty() ? QString() : job.operation.entry.icon;
    case StateRole:
        return job.state;
    case FractionRole:
        return job.fraction;
    case StageRole:
        return job.stage;
    case CancellableRole:
        return job.cancellable;
    case ErrorRole:
        return job.error;
    default:
        return {};
    }
}

QHash<int, QByteArray> JobQueue::roleNames() const
{
    return {{JobRole, "job"},           {TitleRole, "title"}, {IconRole, "iconName"},           {StateRole, "jobState"},
            {FractionRole, "fraction"}, {StageRole, "stage"}, {CancellableRole, "cancellable"}, {ErrorRole, "error"}};
}
