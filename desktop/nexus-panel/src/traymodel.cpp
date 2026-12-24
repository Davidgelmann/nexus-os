#include "traymodel.h"

#include "dbusvalue.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QLoggingCategory>
#include <QTimer>

#include <algorithm>
#include <chrono>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcTray, "nexus.panel.tray")

TrayModel::TrayModel(QObject *parent)
    : QAbstractListModel(parent)
    , m_registryOwner(StatusNotifierWatcher::serviceName(), QDBusConnection::sessionBus(),
                      QDBusServiceWatcher::WatchForOwnerChange)
    , m_hostName("org.kde.StatusNotifierHost-"_L1 + QString::number(QCoreApplication::applicationPid()))
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.registerService(m_hostName)) {
        qCWarning(lcTray) << "Cannot register as tray host:" << bus.lastError().message();
    }
    const QString service = StatusNotifierWatcher::serviceName();
    const QString path = StatusNotifierWatcher::objectPath();
    bus.connect(service, path, service, u"StatusNotifierItemRegistered"_s, this, SLOT(add(QString)));
    bus.connect(service, path, service, u"StatusNotifierItemUnregistered"_s, this, SLOT(remove(QString)));
    connect(&m_registryOwner, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &, const QString &, const QString &newOwner) {
                clear();
                if (!newOwner.isEmpty()) {
                    connectToRegistry();
                }
            });
    connectToRegistry();
}

void TrayModel::connectToRegistry()
{
    const QString service = StatusNotifierWatcher::serviceName();
    const QString path = StatusNotifierWatcher::objectPath();
    QDBusConnection bus = QDBusConnection::sessionBus();

    QDBusMessage host = QDBusMessage::createMethodCall(service, path, service, u"RegisterStatusNotifierHost"_s);
    host << m_hostName;
    bus.call(host, QDBus::NoBlock);

    QDBusMessage list = QDBusMessage::createMethodCall(service, path, u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
    list << service << u"RegisteredStatusNotifierItems"_s;
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(list), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *finished) {
        finished->deleteLater();
        const QDBusPendingReply<QVariant> reply = *finished;
        if (reply.isError()) {
            qCWarning(lcTray) << "Cannot read the tray registry:" << reply.error().message();
            return;
        }
        const QStringList items = nexus::fromDBus(reply.value()).toStringList();
        for (const QString &item : items) {
            add(item);
        }
    });
    // The watcher belongs to this object, which clang-tidy does not see here.
    // NOLINTNEXTLINE(clang-analyzer-cplusplus.NewDeleteLeaks)
}

int TrayModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant TrayModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid) || role != ItemRole) {
        return {};
    }
    return QVariant::fromValue(m_visible.at(index.row()));
}

void TrayModel::add(const QString &address)
{
    const auto sameAddress = [&address](const StatusNotifierItem *item) { return item->address() == address; };
    if (!address.contains(u'/') || std::ranges::any_of(m_items, sameAddress)) {
        return;
    }
    auto *item = new StatusNotifierItem(address, this);
    m_items.append(item);
    connect(item, &StatusNotifierItem::changed, this, [this, item] { updateVisibility(item); });
}

void TrayModel::remove(const QString &address)
{
    const QList<StatusNotifierItem *> items = m_items;
    for (StatusNotifierItem *item : items) {
        if (item->address() == address) {
            hide(item);
            m_items.removeOne(item);
            item->disconnect(this);
            // The delegate still shows it while it fades out.
            QTimer::singleShot(std::chrono::seconds(1), item, &QObject::deleteLater);
        }
    }
}

void TrayModel::clear()
{
    const QList<StatusNotifierItem *> items = m_items;
    for (const StatusNotifierItem *item : items) {
        remove(item->address());
    }
}

void TrayModel::updateVisibility(StatusNotifierItem *item)
{
    if (!item->active()) {
        hide(item);
        return;
    }
    if (m_visible.contains(item)) {
        return;
    }
    const auto position = m_items.indexOf(item);
    const auto row = int(std::ranges::count_if(
        m_visible, [this, position](StatusNotifierItem *other) { return m_items.indexOf(other) < position; }));
    beginInsertRows({}, row, row);
    m_visible.insert(row, item);
    endInsertRows();
    Q_EMIT countChanged();
}

void TrayModel::hide(StatusNotifierItem *item)
{
    const auto row = int(m_visible.indexOf(item));
    if (row >= 0) {
        beginRemoveRows({}, row, row);
        m_visible.removeAt(row);
        endRemoveRows();
        Q_EMIT countChanged();
    }
}
