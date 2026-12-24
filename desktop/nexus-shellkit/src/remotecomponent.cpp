#include "remotecomponent.h"

#include "componentservice.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcRemote, "nexus.shellkit.remote")

RemoteComponent::RemoteComponent(QObject *parent)
    : QObject(parent)
{
    m_watcher.setConnection(QDBusConnection::sessionBus());
    m_watcher.setWatchMode(QDBusServiceWatcher::WatchForOwnerChange);
    connect(&m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &, const QString &, const QString &newOwner) { setAvailable(!newOwner.isEmpty()); });
}

void RemoteComponent::setComponent(const QString &component)
{
    if (m_component == component) {
        return;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString signal = QStringLiteral("StatusChanged");
    if (!m_component.isEmpty()) {
        bus.disconnect(ComponentService::serviceName(m_component), ComponentService::objectPath(),
                       ComponentService::interfaceName(), signal, this, SLOT(updateStatus(QVariantMap)));
    }
    m_component = component;
    const QString service = ComponentService::serviceName(component);
    m_watcher.setWatchedServices({service});
    bus.connect(service, ComponentService::objectPath(), ComponentService::interfaceName(), signal, this,
                SLOT(updateStatus(QVariantMap)));
    Q_EMIT componentChanged();
    setAvailable(false);
    // Fails when the component is not running. The watcher reports its start.
    fetchStatus();
}

void RemoteComponent::setAvailable(bool available)
{
    if (!available) {
        updateStatus({});
    }
    if (m_available != available) {
        m_available = available;
        Q_EMIT availableChanged();
        if (available) {
            fetchStatus();
        }
    }
}

void RemoteComponent::fetchStatus()
{
    QDBusMessage message =
        QDBusMessage::createMethodCall(ComponentService::serviceName(m_component), ComponentService::objectPath(),
                                       ComponentService::interfaceName(), QStringLiteral("Status"));
    message.setAutoStartService(false);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, asked = m_component](QDBusPendingCallWatcher *call) {
                call->deleteLater();
                const QDBusPendingReply<QVariantMap> reply = *call;
                if (asked != m_component || reply.isError()) {
                    return;
                }
                if (!m_available) {
                    m_available = true;
                    Q_EMIT availableChanged();
                }
                updateStatus(reply.value());
            });
}

void RemoteComponent::updateStatus(const QVariantMap &status)
{
    if (m_status != status) {
        m_status = status;
        Q_EMIT statusChanged();
    }
}

void RemoteComponent::call(const QString &method, const QVariantList &arguments)
{
    QDBusMessage message =
        QDBusMessage::createMethodCall(ComponentService::serviceName(m_component), ComponentService::objectPath(),
                                       ComponentService::interfaceName(), method);
    message.setArguments(arguments);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, method](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        if (call->isError()) {
            qCWarning(lcRemote) << m_component << method << "failed:" << call->error().message();
        }
    });
}
