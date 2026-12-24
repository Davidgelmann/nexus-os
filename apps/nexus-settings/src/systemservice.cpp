#include "systemservice.h"

#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QLoggingCategory>

#include <chrono>
#include <utility>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcSystemService, "nexus.settings.systemservice")

namespace
{

// Time to type a password.
constexpr std::chrono::milliseconds CallTimeout = std::chrono::minutes(5);

QString explain(const QDBusError &error)
{
    const QString name = error.name();
    if (error.type() == QDBusError::AccessDenied || name.endsWith("InteractiveAuthorizationRequired"_L1) ||
        name.startsWith("org.freedesktop.PolicyKit1"_L1)) {
        return SystemService::tr("The change was not authorized, so nothing was changed.");
    }
    if (error.type() == QDBusError::NoReply || error.type() == QDBusError::Timeout) {
        return SystemService::tr("The system did not answer in time. Try again.");
    }
    return SystemService::tr("The change did not work: %1").arg(error.message());
}

} // namespace

SystemService::SystemService(const QDBusConnection &bus, Address address, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
    , m_address(std::move(address))
{
    m_bus.connect(m_address.name, m_address.path, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s, this,
                  SLOT(onPropertiesChanged(QString, QVariantMap, QStringList)));
    fetch();
}

void SystemService::fetch()
{
    QDBusMessage message = QDBusMessage::createMethodCall(m_address.name, m_address.path,
                                                          u"org.freedesktop.DBus.Properties"_s, u"GetAll"_s);
    message << m_address.name;
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *watcher;
        m_ready = !reply.isError();
        m_unavailable = reply.isError();
        if (m_ready) {
            m_values = reply.value();
            Q_EMIT valuesChanged();
        } else {
            qCInfo(lcSystemService) << m_address.name << "is not available:" << reply.error().message();
        }
        Q_EMIT stateChanged();
    });
}

void SystemService::onPropertiesChanged(const QString &interface, const QVariantMap &changed,
                                        const QStringList &invalidated)
{
    if (interface != m_address.name) {
        return;
    }
    m_values.insert(changed);
    Q_EMIT valuesChanged();
    if (!invalidated.isEmpty()) {
        fetch();
    }
}

void SystemService::call(const QString &method, const QVariantList &arguments,
                         const std::function<void(const QDBusMessage &)> &finished)
{
    QDBusMessage message = QDBusMessage::createMethodCall(m_address.name, m_address.path, m_address.name, method);
    message.setArguments(arguments);
    message.setInteractiveAuthorizationAllowed(true);
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(message, int(CallTimeout.count())), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, finished] {
        watcher->deleteLater();
        finished(watcher->reply());
    });
}

void SystemService::change(const QString &method, const QVariantList &arguments)
{
    ++m_pending;
    Q_EMIT stateChanged();
    call(method, arguments, [this, method](const QDBusMessage &reply) {
        --m_pending;
        Q_EMIT stateChanged();
        if (reply.type() == QDBusMessage::ErrorMessage) {
            const QDBusError error(reply);
            qCWarning(lcSystemService) << method << "failed:" << error.name() << error.message();
            Q_EMIT failed(explain(error));
        }
        // Also after an error, so a switch goes back to the true state.
        fetch();
    });
}
