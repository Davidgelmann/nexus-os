#include "statusnotifierwatcher.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QLoggingCategory>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcWatcher, "nexus.panel.traywatcher")

namespace
{
// A broken application must not fill the memory or the panel.
constexpr qsizetype MaximumItems = 100;
} // namespace

QString StatusNotifierWatcher::serviceName()
{
    return u"org.kde.StatusNotifierWatcher"_s;
}

QString StatusNotifierWatcher::objectPath()
{
    return u"/StatusNotifierWatcher"_s;
}

StatusNotifierWatcher::StatusNotifierWatcher(QObject *parent)
    : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    m_serviceWatcher.setConnection(bus);
    m_serviceWatcher.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(&m_serviceWatcher, &QDBusServiceWatcher::serviceUnregistered, this, &StatusNotifierWatcher::removeService);
    if (!bus.isConnected()) {
        return;
    }
    if (!bus.registerObject(objectPath(), this,
                            QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals |
                                QDBusConnection::ExportAllProperties)) {
        qCWarning(lcWatcher) << "Cannot register the tray registry:" << bus.lastError().message();
        return;
    }
    const auto reply = bus.interface()->registerService(serviceName(), QDBusConnectionInterface::QueueService,
                                                        QDBusConnectionInterface::DontAllowReplacement);
    if (reply.value() != QDBusConnectionInterface::ServiceRegistered) {
        qCInfo(lcWatcher) << "Another process provides the tray registry";
    }
}

QString StatusNotifierWatcher::itemAddress(const QString &argument, const QString &sender)
{
    static const QRegularExpression path(u"^(/[A-Za-z0-9_]+)+$"_s);
    static const QRegularExpression name(u"^(:[0-9]+\\.[0-9]+|[A-Za-z_-][A-Za-z0-9_-]*(\\.[A-Za-z0-9_-]+)+)$"_s);
    if (argument.size() > 255 || sender.isEmpty()) {
        return {};
    }
    if (path.match(argument).hasMatch()) {
        return sender + argument;
    }
    if (name.match(argument).hasMatch()) {
        return argument + "/StatusNotifierItem"_L1;
    }
    return {};
}

void StatusNotifierWatcher::RegisterStatusNotifierItem(const QString &service)
{
    // Called by the panel itself there is no message, so no sender either.
    const QString sender = calledFromDBus() ? message().service() : QString();
    const QString item = itemAddress(service, sender);
    if (item.isEmpty()) {
        if (calledFromDBus()) {
            sendErrorReply(QDBusError::InvalidArgs, u"Expected a bus name or an object path"_s);
        }
        return;
    }
    if (m_items.contains(item) || m_items.size() >= MaximumItems) {
        return;
    }
    const QString owner = item.section(u'/', 0, 0);
    if (!connection().interface()->isServiceRegistered(owner).value()) {
        sendErrorReply(QDBusError::ServiceUnknown, u"No such bus name"_s);
        return;
    }
    m_serviceWatcher.addWatchedService(owner);
    m_items.append(item);
    Q_EMIT StatusNotifierItemRegistered(item);
}

void StatusNotifierWatcher::RegisterStatusNotifierHost(const QString &service)
{
    if (service.isEmpty() || service.size() > 255 || m_hosts.contains(service) || m_hosts.size() >= MaximumItems) {
        return;
    }
    m_serviceWatcher.addWatchedService(service);
    m_hosts.append(service);
    Q_EMIT StatusNotifierHostRegistered();
}

void StatusNotifierWatcher::removeService(const QString &service)
{
    m_serviceWatcher.removeWatchedService(service);
    if (m_hosts.removeAll(service) > 0) {
        Q_EMIT StatusNotifierHostUnregistered();
    }
    const QStringList items = m_items;
    for (const QString &item : items) {
        if (item.section(u'/', 0, 0) == service) {
            m_items.removeAll(item);
            Q_EMIT StatusNotifierItemUnregistered(item);
        }
    }
}
