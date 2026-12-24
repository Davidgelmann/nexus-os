#include "dbusmenu.h"

#include "dbusvalue.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDateTime>
#include <QIcon>
#include <QLoggingCategory>

#include <chrono>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcMenu, "nexus.panel.menu")

namespace
{

constexpr qsizetype MaximumLabel = 200;
// Of all submenus together. QML copies the whole menu.
constexpr qsizetype MaximumEntries = 1000;

QString menuInterface()
{
    return u"com.canonical.dbusmenu"_s;
}

// Nesting is limited by D-Bus. `room` is the number of entries that may follow.
// NOLINTNEXTLINE(misc-no-recursion)
QVariantList readChildren(const QVariant &node, qsizetype &room)
{
    QVariantList result;
    const QVariantList children = node.toList().value(2).toList();
    for (const QVariant &child : children) {
        if (room <= 0) {
            break;
        }
        const QVariantList parts = child.toList();
        const QVariantMap properties = parts.value(1).toMap();
        if (parts.size() < 3 || !properties.value(u"visible"_s, true).toBool()) {
            continue;
        }
        const bool separator = properties.value(u"type"_s).toString() == "separator"_L1;
        // No line at the top and no two in a row.
        if (separator && (result.isEmpty() || result.constLast().toMap().value(u"separator"_s).toBool())) {
            continue;
        }
        --room;
        const QString iconName = properties.value(u"icon-name"_s).toString();
        QVariant icon;
        if (!iconName.isEmpty() && QIcon::hasThemeIcon(iconName)) {
            icon = QIcon::fromTheme(iconName);
        } else if (const QByteArray data = properties.value(u"icon-data"_s).toByteArray(); !data.isEmpty()) {
            icon = data;
        }
        const QString check = properties.value(u"toggle-type"_s).toString();
        const bool isSubmenu = properties.value(u"children-display"_s).toString() == "submenu"_L1;
        result.append(QVariantMap{
            {u"id"_s, parts.at(0).toInt()},
            {u"label"_s, DBusMenu::plainLabel(properties.value(u"label"_s).toString())},
            {u"enabled"_s, properties.value(u"enabled"_s, true).toBool()},
            {u"separator"_s, separator},
            {u"check"_s, check == "checkmark"_L1 || check == "radio"_L1 ? check : QString()},
            {u"checked"_s, properties.value(u"toggle-state"_s).toInt() == 1},
            {u"icon"_s, icon},
            {u"isSubmenu"_s, isSubmenu},
            {u"submenu"_s, isSubmenu ? readChildren(child, room) : QVariantList()},
        });
    }
    if (!result.isEmpty() && result.constLast().toMap().value(u"separator"_s).toBool()) {
        result.removeLast();
    }
    return result;
}

} // namespace

DBusMenu::DBusMenu(QObject *parent)
    : QObject(parent)
{
    // Applications send one signal for each entry that they change.
    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(std::chrono::milliseconds(20));
    connect(&m_refreshTimer, &QTimer::timeout, this, &DBusMenu::refresh);
}

void DBusMenu::connectSignals(bool connect)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    for (const auto &signal : {"LayoutUpdated"_L1, "ItemsPropertiesUpdated"_L1}) {
        if (connect) {
            bus.connect(m_service, m_path, menuInterface(), signal, this, SLOT(scheduleRefresh()));
        } else {
            bus.disconnect(m_service, m_path, menuInterface(), signal, this, SLOT(scheduleRefresh()));
        }
    }
}

void DBusMenu::open(const QString &service, const QString &path)
{
    close();
    m_service = service;
    m_path = path;
    m_items.clear();
    m_loading = true;
    Q_EMIT itemsChanged();
    connectSignals(true);
    aboutToShow(0);
    sendEvent(0, u"opened"_s);
    refresh();
}

void DBusMenu::close()
{
    if (m_path.isEmpty()) {
        return;
    }
    connectSignals(false);
    m_refreshTimer.stop();
    ++m_request;
    sendEvent(0, u"closed"_s);
    m_path.clear();
    // The entries stay, because the popup still fades out.
}

void DBusMenu::openSubmenu(int id)
{
    aboutToShow(id);
    sendEvent(id, u"opened"_s);
}

void DBusMenu::trigger(int id)
{
    sendEvent(id, u"clicked"_s);
}

void DBusMenu::aboutToShow(int id)
{
    if (m_path.isEmpty()) {
        return;
    }
    QDBusMessage message = QDBusMessage::createMethodCall(m_service, m_path, menuInterface(), u"AboutToShow"_s);
    message << id;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, request = m_request](QDBusPendingCallWatcher *finished) {
                finished->deleteLater();
                const QDBusPendingReply<bool> reply = *finished;
                if (request == m_request && !reply.isError() && reply.value()) {
                    scheduleRefresh();
                }
            });
}

void DBusMenu::sendEvent(int id, const QString &event)
{
    if (m_path.isEmpty()) {
        return;
    }
    QDBusMessage message = QDBusMessage::createMethodCall(m_service, m_path, menuInterface(), u"Event"_s);
    message << id << event << QVariant::fromValue(QDBusVariant(0)) << quint32(QDateTime::currentSecsSinceEpoch());
    QDBusConnection::sessionBus().call(message, QDBus::NoBlock);
}

void DBusMenu::refresh()
{
    if (m_path.isEmpty()) {
        return;
    }
    QDBusMessage message = QDBusMessage::createMethodCall(m_service, m_path, menuInterface(), u"GetLayout"_s);
    // The whole menu with all properties.
    message << 0 << -1 << QStringList();
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, request = m_request](QDBusPendingCallWatcher *finished) {
                finished->deleteLater();
                if (request != m_request) {
                    return;
                }
                m_loading = false;
                const QDBusMessage reply = finished->reply();
                if (reply.type() == QDBusMessage::ErrorMessage || reply.arguments().size() < 2) {
                    qCWarning(lcMenu) << "Cannot read the menu of" << m_service << reply.errorMessage();
                    Q_EMIT itemsChanged();
                    Q_EMIT failed();
                    return;
                }
                m_items = parseChildren(nexus::fromDBus(reply.arguments().at(1)));
                Q_EMIT itemsChanged();
            });
}

QVariantList DBusMenu::parseChildren(const QVariant &node)
{
    qsizetype room = MaximumEntries;
    return readChildren(node, room);
}

QString DBusMenu::plainLabel(const QString &label)
{
    QString result;
    bool escaped = false;
    for (const QChar character : label.left(2 * MaximumLabel)) {
        escaped = character == u'_' && !escaped;
        if (!escaped) {
            result += character;
        }
    }
    return result.simplified().left(MaximumLabel);
}
