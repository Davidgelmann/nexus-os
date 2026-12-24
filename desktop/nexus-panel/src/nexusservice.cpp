#include "nexusservice.h"

#include "dbusvalue.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QLoggingCategory>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcNexusService, "nexus.panel.service")

namespace
{
QString propertiesInterface()
{
    return u"org.freedesktop.DBus.Properties"_s;
}
} // namespace

QString NexusService::busName()
{
    return u"io.github.davidgelmann.Nexus1"_s;
}

QString NexusService::pathOf(const QString &service)
{
    return "/io/github/davidgelmann/Nexus1/"_L1 + service;
}

QString NexusService::interfaceOf(const QString &service)
{
    return "io.github.davidgelmann.Nexus1."_L1 + service;
}

NexusService::NexusService(QObject *parent)
    : QObject(parent)
    , m_watcher(busName(), QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForOwnerChange)
{
    connect(&m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &, const QString &, const QString &newOwner) {
                if (newOwner.isEmpty()) {
                    reset();
                } else {
                    fetch();
                }
            });
}

void NexusService::setService(const QString &service)
{
    if (m_service == service) {
        return;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString signal = u"PropertiesChanged"_s;
    const char *slot = SLOT(applyChanges(QString, QVariantMap, QStringList));
    if (!m_service.isEmpty()) {
        bus.disconnect(busName(), pathOf(m_service), propertiesInterface(), signal, this, slot);
    }
    m_service = service;
    bus.connect(busName(), pathOf(m_service), propertiesInterface(), signal, this, slot);
    Q_EMIT serviceChanged();
    reset();
    // This also starts the service if it is installed.
    fetch();
}

void NexusService::fetch()
{
    QDBusMessage message =
        QDBusMessage::createMethodCall(busName(), pathOf(m_service), propertiesInterface(), u"GetAll"_s);
    message << interfaceOf(m_service);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, asked = m_service](QDBusPendingCallWatcher *finished) {
                finished->deleteLater();
                const QDBusPendingReply<QVariantMap> reply = *finished;
                if (asked != m_service) {
                    return;
                }
                if (reply.isError()) {
                    qCDebug(lcNexusService) << m_service << "is not available:" << reply.error().message();
                    return;
                }
                m_values = nexus::fromDBus(reply.value()).toMap();
                Q_EMIT valuesChanged();
                if (!m_ready) {
                    m_ready = true;
                    Q_EMIT readyChanged();
                }
            });
}

void NexusService::reset()
{
    m_pending.clear();
    if (m_ready) {
        m_ready = false;
        Q_EMIT readyChanged();
    }
    if (!m_values.isEmpty()) {
        m_values.clear();
        Q_EMIT valuesChanged();
    }
}

void NexusService::applyChanges(const QString &interface, const QVariantMap &changed, const QStringList &invalidated)
{
    if (interface != interfaceOf(m_service)) {
        return;
    }
    if (!invalidated.isEmpty()) {
        fetch();
    }
    // Before the first complete answer there is nothing to update.
    if (!m_ready || changed.isEmpty()) {
        return;
    }
    m_values.insert(nexus::fromDBus(changed).toMap());
    Q_EMIT valuesChanged();
}

void NexusService::set(const QString &property, const QVariant &value)
{
    QVariant typed = value;
    // JavaScript sends 1.0 as an integer, but D-Bus needs the exact type.
    if (const auto known = m_values.constFind(property); known != m_values.cend() && known->isValid()) {
        if (!typed.convert(known->metaType())) {
            qCWarning(lcNexusService) << "Wrong type for" << m_service << property << value;
            return;
        }
    }
    if (const auto running = m_pending.find(property); running != m_pending.end()) {
        *running = typed;
        return;
    }
    m_pending.insert(property, {});
    sendSet(property, typed);
}

void NexusService::sendSet(const QString &property, const QVariant &value)
{
    QDBusMessage message =
        QDBusMessage::createMethodCall(busName(), pathOf(m_service), propertiesInterface(), u"Set"_s);
    message << interfaceOf(m_service) << property << QVariant::fromValue(QDBusVariant(value));
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, property](QDBusPendingCallWatcher *finished) {
        finished->deleteLater();
        if (finished->isError()) {
            const QDBusError error = finished->error();
            qCWarning(lcNexusService) << "Cannot set" << m_service << property << error.message();
            Q_EMIT failed(property, error.name(), error.message());
        }
        const QVariant next = m_pending.value(property);
        if (next.isValid()) {
            m_pending[property] = {};
            sendSet(property, next);
        } else {
            m_pending.remove(property);
        }
    });
}

void NexusService::call(const QString &method, const QVariantList &arguments, const QJSValue &callback)
{
    QDBusMessage message = QDBusMessage::createMethodCall(busName(), pathOf(m_service), interfaceOf(m_service), method);
    message.setArguments(arguments);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(
        watcher, &QDBusPendingCallWatcher::finished, this, [this, method, callback](QDBusPendingCallWatcher *finished) {
            finished->deleteLater();
            const QDBusMessage reply = finished->reply();
            const bool isError = reply.type() == QDBusMessage::ErrorMessage;
            if (isError) {
                qCWarning(lcNexusService) << m_service << method << "failed:" << reply.errorMessage();
                Q_EMIT failed(method, reply.errorName(), reply.errorMessage());
            }
            QJSEngine *engine = qjsEngine(this);
            if (engine == nullptr || !callback.isCallable()) {
                return;
            }
            const QVariant result =
                isError || reply.arguments().isEmpty() ? QVariant() : nexus::fromDBus(reply.arguments().constFirst());
            callback.call({engine->toScriptValue(result), QJSValue(isError ? reply.errorName() : QString())});
        });
}
