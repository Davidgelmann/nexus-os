#include "nexusjob.h"

#include <QTimer>

#include <chrono>

namespace
{
// A job that another NexusService started can be known here before the service
// announces it. This is far longer than that takes.
constexpr std::chrono::seconds announcementLimit{3};
} // namespace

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
        // What was unknown while the service was loading can be decided now.
        connect(m_service, &NexusService::readyChanged, this, [this] {
            if (m_running && m_service->isReady()) {
                follow();
            }
        });
        connect(m_service, &NexusService::loadFailed, this, [this] {
            if (m_running) {
                follow();
            }
        });
        connect(m_service, &NexusService::serviceChanged, this, [this] {
            if (!m_ended) {
                follow();
            }
        });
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
    m_ended = false;
    if (!m_service || m_service->service().isEmpty() || m_jobId.isEmpty()) {
        update({}, false);
        return;
    }
    if (const std::optional<NexusService::JobState> state = m_service->jobState(m_jobId)) {
        if (state->finished) {
            endLater(*state);
        } else {
            update(*state, true);
        }
        return;
    }
    switch (m_service->state()) {
    case NexusService::State::Unavailable:
        endLater({.error = QStringLiteral("NotAvailable"), .message = QStringLiteral("The service is not running")});
        break;
    case NexusService::State::Loading:
        // readyChanged or loadFailed leads back here.
        update({}, true);
        break;
    case NexusService::State::Ready:
        update({}, true);
        QTimer::singleShot(announcementLimit, this, [this, generation] {
            if (generation == m_generation) {
                giveUpIfUnknown();
            }
        });
        break;
    }
}

void NexusJob::giveUpIfUnknown()
{
    if (!m_running) {
        return;
    }
    if (const std::optional<NexusService::JobState> state = m_service->jobState(m_jobId)) {
        update(*state, true);
        return;
    }
    end({.error = QStringLiteral("NotFound"), .message = QStringLiteral("The service does not know this job")});
}

void NexusJob::end(const NexusService::JobState &state)
{
    const int generation = m_generation;
    m_ended = true;
    update(state, false);
    // A handler may have turned this object to another job.
    if (generation == m_generation) {
        Q_EMIT finished(state.success, state.error, state.message);
    }
}

// The code that sets the ID runs to its end before `finished`.
void NexusJob::endLater(const NexusService::JobState &state)
{
    const int generation = m_generation;
    m_ended = true;
    update(state, false);
    QMetaObject::invokeMethod(
        this,
        [this, state, generation] {
            if (generation == m_generation) {
                Q_EMIT finished(state.success, state.error, state.message);
            }
        },
        Qt::QueuedConnection);
}

void NexusJob::update(const NexusService::JobState &state, bool running)
{
    // Everything is stored before the first signal, so that a handler which
    // turns this object to another job is not overwritten with the old one.
    // Two unknown or two equal reports are exactly equal, never nearly.
    const bool newFraction = state.fraction != m_fraction;
    const bool newStage = state.stage != m_stage;
    const bool newRunning = running != m_running;
    m_fraction = state.fraction;
    m_stage = state.stage;
    m_running = running;
    if (newFraction) {
        Q_EMIT fractionChanged();
    }
    if (newStage) {
        Q_EMIT stageChanged();
    }
    if (newRunning) {
        Q_EMIT runningChanged();
    }
}

void NexusJob::onNotified(const QString &name, const QJSValue &args)
{
    if (!m_running || (name != u"JobProgress" && name != u"JobFinished") || args.property(0).toString() != m_jobId) {
        return;
    }
    const std::optional<NexusService::JobState> state = m_service->jobState(m_jobId);
    if (!state) {
        return;
    }
    if (state->finished) {
        end(*state);
    } else {
        update(*state, true);
    }
}

void NexusJob::onLost()
{
    if (m_running) {
        end({.fraction = m_fraction,
             .stage = m_stage,
             .error = QStringLiteral("NotAvailable"),
             .message = QStringLiteral("The service stopped")});
    }
}
