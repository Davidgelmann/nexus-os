#include "servicestate.h"

#include <QLoggingCategory>

using namespace Qt::StringLiterals;

namespace
{

Q_LOGGING_CATEGORY(log, "nexus.updatecenter.service")

/// Starting the services on demand can take a moment.
constexpr int ConnectTimeout = 4000;

} // namespace

ServiceState::ServiceState(QObject *parent)
    : QObject(parent)
{
    m_connectTimer.setSingleShot(true);
    m_connectTimer.start(ConnectTimeout);
    connect(&m_connectTimer, &QTimer::timeout, this, &ServiceState::changed);
    connect(&m_jobs, &JobTracker::finished, this, &ServiceState::onFinished);
    connect(&m_jobs, &JobTracker::changed, this, [this] {
        if (!m_jobs.current()) {
            m_cancelling = false;
        }
        Q_EMIT changed();
    });
}

void ServiceState::setTimeouts(int connectMilliseconds, int graceMilliseconds)
{
    if (m_connectTimer.isActive()) {
        m_connectTimer.start(connectMilliseconds);
    }
    m_jobs.setGrace(graceMilliseconds);
}

void ServiceState::setReady(bool ready)
{
    if (m_ready == ready) {
        return;
    }
    m_ready = ready;
    m_connectTimer.stop();
    m_cancelling = false;
    if (!ready) {
        readyLost();
    }
    sync();
}

void ServiceState::setValues(const QVariantMap &values)
{
    m_values = values;
    sync();
}

void ServiceState::sync()
{
    m_jobs.setReady(m_ready);
    if (m_ready) {
        m_jobs.setJobs(m_values.value(u"Jobs"_s).toList());
        valuesUpdated();
    }
    Q_EMIT changed();
}

bool ServiceState::available() const
{
    return m_ready && m_values.value(u"Available"_s).toBool();
}

bool ServiceState::busy() const
{
    return m_jobs.expecting() || m_jobs.current().has_value();
}

double ServiceState::fraction() const
{
    const auto job = m_jobs.current();
    return job ? job->fraction : -1;
}

QString ServiceState::stage() const
{
    const auto job = m_jobs.current();
    return job ? job->stage : QString();
}

bool ServiceState::cancellable() const
{
    const auto job = m_jobs.current();
    return m_ready && job && job->cancellable;
}

QString ServiceState::jobKind() const
{
    const auto job = m_jobs.current();
    return job ? normalKind(job->kind) : QString();
}

void ServiceState::notified(const QString &name, const QJSValue &arguments)
{
    signalReceived(name, arguments.toVariant().toList());
}

void ServiceState::signalReceived(const QString &name, const QVariantList &arguments)
{
    if (name == "JobProgress"_L1 && arguments.size() >= 3) {
        m_jobs.progress(arguments.at(0).toString(), arguments.at(1).toDouble(), arguments.at(2).toString());
    } else if (name == "JobFinished"_L1 && arguments.size() >= 4) {
        m_jobs.finish(arguments.at(0).toString(), arguments.at(1).toBool(), arguments.at(2).toString(),
                      arguments.at(3).toString());
    }
}

void ServiceState::call(const QString &method, const QVariantList &arguments, const Callback &callback)
{
    const int token = ++m_lastToken;
    m_calls.insert(token, callback);
    Q_EMIT callRequested(method, arguments, token);
}

void ServiceState::reply(int token, const QVariant &result, const QString &errorName, const QString &errorMessage)
{
    const Callback callback = m_calls.take(token);
    if (callback) {
        callback(result, errorName, errorMessage);
    }
}

void ServiceState::startJob(const QString &kind, const QString &method, const QVariantList &arguments)
{
    dismiss();
    m_jobs.expect(kind);
    call(method, arguments, [this, kind](const QVariant &result, const QString &errorName, const QString &message) {
        if (errorName.isEmpty()) {
            m_jobs.accept(result.toString());
            return;
        }
        m_jobs.reject();
        onFinished({kind, false, errorName, message});
        Q_EMIT changed();
    });
}

void ServiceState::cancelJob()
{
    const auto job = m_jobs.current();
    if (!job || !job->cancellable || m_cancelling) {
        return;
    }
    m_cancelling = true;
    m_problem.clear();
    Q_EMIT changed();
    call(u"CancelJob"_s, {job->id}, [this](const QVariant &, const QString &errorName, const QString &) {
        // The job can have ended in between. Then there is nothing to report.
        if (!errorName.isEmpty() && m_jobs.current()) {
            m_cancelling = false;
            setProblem(u"cancel-job"_s);
        }
    });
}

void ServiceState::dismiss()
{
    m_failure = {};
    m_cancelledAction.clear();
    m_problem.clear();
    Q_EMIT changed();
}

void ServiceState::fail(const JobResult &failure)
{
    qCWarning(log) << failure.kind << "failed:" << failure.error << failure.message;
    m_failure = failure;
    Q_EMIT changed();
}

void ServiceState::setProblem(const QString &problem)
{
    m_problem = problem;
    Q_EMIT changed();
}

void ServiceState::onFinished(const JobResult &result)
{
    m_cancelling = false;
    const QString kind = normalKind(result.kind);
    jobEnded(kind, result.success);
    if (result.success) {
        // Another program can have done what failed here.
        const bool installs = kind == "install"_L1 || kind == "prepare"_L1;
        if (kind == m_failure.kind ||
            (installs && (m_failure.kind == "install"_L1 || m_failure.kind == "prepare"_L1))) {
            m_failure = {};
        }
        Q_EMIT jobSucceeded(kind);
    } else if (result.error == "Cancelled"_L1) {
        m_cancelledAction = kind;
    } else if (kind != "other"_L1) {
        // Work that another program started, such as installing an application,
        // is reported by that program.
        fail({kind, false, result.error, result.message});
    }
}
