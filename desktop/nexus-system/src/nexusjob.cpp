#include "nexusjob.h"

NexusJob::NexusJob(QObject *parent)
    : QObject(parent)
{
}

void NexusJob::setService(NexusService *service)
{
    if (service == m_service) {
        return;
    }
    if (m_service) {
        disconnect(m_service, nullptr, this, nullptr);
    }
    m_service = service;
    if (m_service) {
        connect(m_service, &NexusService::notified, this, &NexusJob::onNotified);
        connect(m_service, &NexusService::lost, this, &NexusJob::onLost);
        connect(m_service, &QObject::destroyed, this, [this] {
            m_service = nullptr;
            Q_EMIT serviceChanged();
            follow();
        });
    }
    Q_EMIT serviceChanged();
    follow();
}

void NexusJob::setJobId(const QString &jobId)
{
    if (jobId == m_jobId) {
        return;
    }
    m_jobId = jobId;
    Q_EMIT jobIdChanged();
    follow();
}

void NexusJob::componentComplete()
{
    m_complete = true;
    follow();
}

void NexusJob::follow()
{
    // While QML creates the object, the ID can be set before the service.
    if (!m_complete) {
        return;
    }
    const int generation = ++m_generation;
    if (!m_service || m_jobId.isEmpty()) {
        update({}, false);
        return;
    }
    const NexusService::JobState state = m_service->jobState(m_jobId);
    update(state, !state.finished);
    if (state.finished) {
        // Later, so that the code that sets the ID runs to its end first.
        QMetaObject::invokeMethod(
            this,
            [this, state, generation] {
                if (generation == m_generation) {
                    Q_EMIT finished(state.success, state.error, state.message);
                }
            },
            Qt::QueuedConnection);
    }
}

void NexusJob::update(const NexusService::JobState &state, bool running)
{
    // Two unknown or two equal reports are exactly equal, never nearly.
    if (state.fraction != m_fraction) {
        m_fraction = state.fraction;
        Q_EMIT fractionChanged();
    }
    if (state.stage != m_stage) {
        m_stage = state.stage;
        Q_EMIT stageChanged();
    }
    if (running != m_running) {
        m_running = running;
        Q_EMIT runningChanged();
    }
}

void NexusJob::onNotified(const QString &name, const QJSValue &args)
{
    if (!m_running || (name != u"JobProgress" && name != u"JobFinished") || args.property(0).toString() != m_jobId) {
        return;
    }
    const NexusService::JobState state = m_service->jobState(m_jobId);
    update(state, !state.finished);
    if (state.finished) {
        Q_EMIT finished(state.success, state.error, state.message);
    }
}

void NexusJob::onLost()
{
    if (m_running) {
        update({.fraction = m_fraction, .stage = m_stage}, false);
        Q_EMIT finished(false, QStringLiteral("NotAvailable"), QStringLiteral("The service stopped"));
    }
}
