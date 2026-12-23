#include "nexusservice.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QJSEngine>
#include <QMetaMethod>

using namespace Qt::StringLiterals;

namespace
{

QVariant plain(const QVariant &value)
{
    if (value.metaType() == QMetaType::fromType<QDBusVariant>()) {
        return plain(value.value<QDBusVariant>().variant());
    }
    if (value.metaType() != QMetaType::fromType<QDBusArgument>()) {
        return value;
    }
    const auto argument = value.value<QDBusArgument>();
    if (argument.currentType() == QDBusArgument::ArrayType) {
        QVariantList list;
        argument.beginArray();
        while (!argument.atEnd()) {
            list.append(plain(argument.asVariant()));
        }
        argument.endArray();
        return list;
    }
    if (argument.currentType() == QDBusArgument::MapType) {
        QVariantMap map;
        argument.beginMap();
        while (!argument.atEnd()) {
            argument.beginMapEntry();
            const QString key = argument.asVariant().toString();
            map.insert(key, plain(argument.asVariant()));
            argument.endMapEntry();
        }
        argument.endMap();
        return map;
    }
    return argument.asVariant();
}

QVariantMap error(const QDBusError &from)
{
    return {{u"name"_s, from.name().section(u'.', -1)}, {u"message"_s, from.message()}};
}

} // namespace

NexusService::NexusService(QObject *parent)
    : QObject(parent)
{
    connect(&m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &, const QString &, const QString &owner) {
                if (owner.isEmpty()) {
                    setReady(false);
                } else {
                    fetch();
                }
            });
}

QDBusConnection NexusService::bus() const
{
    return m_service == "Recovery"_L1 ? QDBusConnection::systemBus() : QDBusConnection::sessionBus();
}

void NexusService::setService(const QString &service)
{
    if (!m_service.isEmpty() || service.isEmpty()) {
        return;
    }
    m_service = service;
    const bool recovery = service == "Recovery"_L1;
    m_name = recovery ? u"io.github.davidgelmann.NexusRecovery1"_s : u"io.github.davidgelmann.Nexus1"_s;
    m_interface = recovery ? m_name : m_name + u'.' + service;
    m_path = u'/' + QString(m_interface).replace(u'.', u'/');
    m_watcher.setConnection(bus());
    m_watcher.setWatchMode(QDBusServiceWatcher::WatchForOwnerChange);
    m_watcher.addWatchedService(m_name);
    bus().connect(m_name, m_path, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s, this,
                  SLOT(onPropertiesChanged(QString, QVariantMap, QStringList)));
    for (const char *signal : {"JobProgress", "JobFinished", "PairingRequested", "PairingEnded"}) {
        bus().connect(m_name, m_path, m_interface, QString::fromLatin1(signal), this, SLOT(onMessage(QDBusMessage)));
    }
    Q_EMIT serviceChanged();
    fetch();
}

void NexusService::fetch()
{
    QDBusMessage message =
        QDBusMessage::createMethodCall(m_name, m_path, u"org.freedesktop.DBus.Properties"_s, u"GetAll"_s);
    message << m_interface;
    auto *watcher = new QDBusPendingCallWatcher(bus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *watcher;
        if (reply.isError()) {
            setReady(false);
            return;
        }
        m_values.clear();
        onPropertiesChanged(m_interface, reply.value(), {});
        setReady(true);
    });
}

void NexusService::setReady(bool ready)
{
    if (m_ready != ready) {
        m_ready = ready;
        Q_EMIT readyChanged();
    }
}

void NexusService::onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &)
{
    if (interface != m_interface) {
        return;
    }
    for (auto it = changed.cbegin(); it != changed.cend(); ++it) {
        m_values.insert(it.key(), plain(it.value()));
    }
    Q_EMIT valuesChanged();
}

void NexusService::onMessage(const QDBusMessage &message)
{
    QVariantList arguments;
    for (const QVariant &argument : message.arguments()) {
        arguments.append(plain(argument));
    }
    Q_EMIT signalReceived(message.member(), arguments);
}

void NexusService::set(const QString &property, const QVariant &value)
{
    QVariant typed = value;
    if (m_values.contains(property)) {
        typed.convert(m_values.value(property).metaType());
    }
    QDBusMessage message =
        QDBusMessage::createMethodCall(m_name, m_path, u"org.freedesktop.DBus.Properties"_s, u"Set"_s);
    message << m_interface << property << QVariant::fromValue(QDBusVariant(typed));
    auto *watcher = new QDBusPendingCallWatcher(bus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, property] {
        watcher->deleteLater();
        if (watcher->isError()) {
            const QVariantMap details = error(watcher->error());
            Q_EMIT failed(property, details.value(u"name"_s).toString(), details.value(u"message"_s).toString());
        }
    });
}

void NexusService::call(const QString &method, const QVariantList &arguments, const QJSValue &callback)
{
    // The introspection data tells which types the method wants.
    const QDBusInterface remote(m_name, m_path, m_interface, bus());
    const QMetaObject *meta = remote.metaObject();
    QVariantList typed = arguments;
    for (int i = meta->methodOffset(); i < meta->methodCount(); ++i) {
        const QMetaMethod candidate = meta->method(i);
        if (candidate.name() == method.toLatin1()) {
            for (int n = 0; n < typed.size() && n < candidate.parameterCount(); ++n) {
                typed[n].convert(candidate.parameterMetaType(n));
            }
        }
    }
    QDBusMessage message = QDBusMessage::createMethodCall(m_name, m_path, m_interface, method);
    message.setArguments(typed);
    message.setInteractiveAuthorizationAllowed(true);
    constexpr int fiveMinutes = 300000;
    auto *watcher = new QDBusPendingCallWatcher(bus().asyncCall(message, fiveMinutes), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, method, callback] {
        watcher->deleteLater();
        QJSEngine *engine = qjsEngine(this);
        if (watcher->isError()) {
            const QVariantMap details = error(watcher->error());
            if (callback.isCallable() && engine != nullptr) {
                callback.call({QJSValue(QJSValue::UndefinedValue), engine->toScriptValue(details)});
            } else {
                Q_EMIT failed(method, details.value(u"name"_s).toString(), details.value(u"message"_s).toString());
            }
            return;
        }
        if (callback.isCallable() && engine != nullptr) {
            const QVariantList results = watcher->reply().arguments();
            callback.call({results.isEmpty() ? QJSValue(QJSValue::UndefinedValue)
                                             : engine->toScriptValue(plain(results.constFirst())),
                           QJSValue(QJSValue::NullValue)});
        }
    });
}
