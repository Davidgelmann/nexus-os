#include "notificationcenter.h"

#include "notificationtext.h"

#include <notificationmanager/notification.h>
#include <notificationmanager/server.h>

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusReply>
#include <QFile>
#include <QLoggingCategory>
#include <QStandardPaths>

using namespace Qt::StringLiterals;
using NotificationManager::Notifications;
using NotificationManager::Server;

Q_LOGGING_CATEGORY(lcCenter, "nexus.notifications")

namespace
{

QString serviceName()
{
    return u"org.freedesktop.Notifications"_s;
}

QString configFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/nexus-os/notifications.conf"_L1;
}

/// Name of the process that has the notification service, for messages.
QString currentOwner()
{
    const QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return {};
    }
    const QDBusReply<uint> pid = bus.interface()->servicePid(serviceName());
    if (!pid.isValid()) {
        return {};
    }
    QFile file(u"/proc/%1/comm"_s.arg(pid.value()));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed() : QString();
}

bool isCritical(const QModelIndex &index)
{
    return index.data(Notifications::UrgencyRole).toInt() == Notifications::CriticalUrgency;
}

bool isJob(const QModelIndex &index)
{
    return index.data(Notifications::TypeRole).toInt() == Notifications::JobType;
}

} // namespace

NotificationCenter::NotificationCenter(QObject *parent)
    : QObject(parent)
    , m_popupList(&m_popups)
    , m_historyList(&m_grouped)
    , m_quietTimer(configFile())
{
    constexpr int defaultPopupLimit = 4;
    constexpr int collapsedGroupSize = 2;

    m_settings.setLive(true);
    connect(&m_settings, &NotificationManager::Settings::settingsChanged, this, &NotificationCenter::applySettings);

    m_all.setShowJobs(true);
    m_all.setShowExpired(true);
    m_all.setShowDismissed(true);
    connect(&m_all, &QAbstractItemModel::rowsInserted, this, &NotificationCenter::onAdded);

    m_popups.setShowJobs(true);
    m_popups.setShowAddedDuringInhibition(false);
    m_popups.setLimit(defaultPopupLimit);
    m_popups.setSortMode(Notifications::SortByTypeAndUrgency);
    m_popups.setSortOrder(Qt::AscendingOrder);

    m_grouped.setShowJobs(true);
    m_grouped.setShowExpired(true);
    m_grouped.setShowDismissed(true);
    m_grouped.setGroupMode(Notifications::GroupApplicationsFlat);
    m_grouped.setGroupLimit(collapsedGroupSize);

    // Many changes can come at once, for example when all are cleared.
    m_recountTimer.setSingleShot(true);
    m_recountTimer.setInterval(0);
    connect(&m_recountTimer, &QTimer::timeout, this, &NotificationCenter::recount);
    const auto schedule = [this] { m_recountTimer.start(); };
    for (Notifications *model : {&m_all, &m_popups}) {
        connect(model, &QAbstractItemModel::rowsInserted, this, schedule);
        connect(model, &QAbstractItemModel::rowsRemoved, this, schedule);
        connect(model, &QAbstractItemModel::dataChanged, this, schedule);
        connect(model, &Notifications::countChanged, this, schedule);
    }
    connect(&m_all, &Notifications::lastReadChanged, this, schedule);

    Server &server = Server::self();
    connect(&server, &Server::notificationAdded, this,
            [this](const NotificationManager::Notification &notification) { markUnread(notification.id()); });
    connect(&server, &Server::notificationReplaced, this,
            [this](uint /*replacedId*/, const NotificationManager::Notification &notification) {
                markUnread(notification.id());
            });
    connect(&server, &Server::validChanged, this, &NotificationCenter::updateServer);
    connect(&server, &Server::inhibitedByApplicationChanged, this, &NotificationCenter::applyInhibition);
    connect(&server, &Server::inhibitionApplicationsChanged, this, &NotificationCenter::silencedByChanged);
    connect(
        &server, &Server::notificationRemoved, this,
        [this](uint id, Server::CloseReason reason) {
            if (reason != Server::CloseReason::Expired) {
                return;
            }
            // The application was told that it ended. A transient one must not
            // stay in the history either, so remove it in this process only.
            const auto found =
                m_all.match(m_all.index(0, 0), Notifications::IdRole, id, 1, Qt::MatchExactly | Qt::MatchWrap);
            if (!found.isEmpty() && found.first().data(Notifications::TransientRole).toBool()) {
                Q_EMIT Server::self().notificationRemoved(id, Server::CloseReason::DismissedByUser);
            }
        },
        Qt::QueuedConnection);

    connect(&m_quietTimer, &QuietTimer::changed, this, &NotificationCenter::quietModeChanged);
    connect(&m_quietTimer, &QuietTimer::ended, this, &NotificationCenter::doNotDisturbEnded);

    // Take over when another notification service ends.
    m_serverWatcher.setConnection(QDBusConnection::sessionBus());
    m_serverWatcher.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    m_serverWatcher.addWatchedService(serviceName());
    connect(&m_serverWatcher, &QDBusServiceWatcher::serviceUnregistered, this, [] { Server::self().init(); });

    applySettings();
    if (QDBusConnection::sessionBus().isConnected()) {
        Server::self().init();
    }
    updateServer();
}

NotificationCenter::~NotificationCenter() = default;

bool NotificationCenter::serverActive() const
{
    return Server::self().isValid();
}

void NotificationCenter::updateServer()
{
    m_serverOwner = serverActive() ? QString() : currentOwner();
    if (!serverActive()) {
        qCWarning(lcCenter) << "Notifications of applications do not arrive here."
                            << (m_serverOwner.isEmpty() ? u"The notification service could not start."_s
                                                        : u"The notification service belongs to "_s + m_serverOwner);
    }
    Q_EMIT serverActiveChanged();
}

void NotificationCenter::applySettings()
{
    m_popups.setBlacklistedDesktopEntries(m_settings.popupBlacklistedApplications());
    m_popups.setBlacklistedNotifyRcNames(m_settings.popupBlacklistedServices());

    m_grouped.setBlacklistedDesktopEntries(m_settings.historyBlacklistedApplications());
    m_grouped.setBlacklistedNotifyRcNames(m_settings.historyBlacklistedServices());
    Notifications::Urgencies kept = Notifications::CriticalUrgency | Notifications::NormalUrgency;
    kept.setFlag(Notifications::LowUrgency, m_settings.lowPriorityHistory());
    m_grouped.setUrgencies(kept);
    applyInhibition();
    m_recountTimer.start();
    Q_EMIT defaultTimeoutChanged();
}

void NotificationCenter::applyInhibition()
{
    Server &server = Server::self();
    const bool quiet = m_doNotDisturb || server.inhibitedByApplication();
    if (quiet && !server.inhibited()) {
        hideToasts(false);
    }
    if (!quiet && server.inhibited()) {
        // They wait in the history as unread. Without this, all of them would
        // appear as toasts now.
        for (int row = 0; row < m_all.rowCount(); ++row) {
            const QModelIndex index = m_all.index(row, 0);
            if (index.data(Notifications::WasAddedDuringInhibitionRole).toBool() && !isCritical(index)) {
                m_all.setData(index, true, Notifications::DismissedRole);
            }
        }
    }
    server.setInhibited(quiet);

    Notifications::Urgencies shown = Notifications::CriticalUrgency;
    if (!quiet) {
        shown |= Notifications::NormalUrgency;
        shown.setFlag(Notifications::LowUrgency, m_settings.lowPriorityPopups());
    }
    m_popups.setUrgencies(shown);
    m_popups.setWhitelistedDesktopEntries(quiet ? m_settings.doNotDisturbPopupWhitelistedApplications()
                                                : QStringList());
    m_popups.setWhitelistedNotifyRcNames(quiet ? m_settings.doNotDisturbPopupWhitelistedServices() : QStringList());
}

void NotificationCenter::setDoNotDisturb(bool enabled)
{
    if (m_doNotDisturb == enabled) {
        return;
    }
    m_doNotDisturb = enabled;
    if (!enabled) {
        m_quietTimer.clear();
    }
    applyInhibition();
    Q_EMIT doNotDisturbChanged();
}

void NotificationCenter::setQuietMode(QuietMode mode)
{
    m_quietTimer.start(QuietTimer::Mode(mode));
}

QStringList NotificationCenter::silencedBy() const
{
    QStringList applications = Server::self().inhibitionApplications();
    applications.removeDuplicates();
    return applications;
}

void NotificationCenter::setPopupLimit(int limit)
{
    if (limit > 0 && limit != m_popups.limit()) {
        m_popups.setLimit(limit);
        m_recountTimer.start();
        Q_EMIT popupLimitChanged();
    }
}

void NotificationCenter::setWindow(QWindow *window)
{
    if (m_popups.window() != window) {
        m_popups.setWindow(window);
        Q_EMIT windowChanged();
    }
}

void NotificationCenter::setHistoryOpen(bool open)
{
    if (m_historyOpen == open) {
        return;
    }
    m_historyOpen = open;
    markAllRead();
    if (open) {
        hideToasts(true);
    }
    Q_EMIT historyOpenChanged();
}

void NotificationCenter::markUnread(uint id)
{
    // The open history shows it at once.
    if (!m_historyOpen) {
        m_unreadIds.insert(id);
        m_recountTimer.start();
    }
}

void NotificationCenter::markAllRead()
{
    m_unreadIds.clear();
    m_recountTimer.start();
    m_all.setLastRead(QDateTime::currentDateTimeUtc());
}

void NotificationCenter::hideToasts(bool alsoCritical)
{
    for (int row = 0; row < m_all.rowCount(); ++row) {
        const QModelIndex index = m_all.index(row, 0);
        if (index.data(Notifications::DismissedRole).toBool() || index.data(Notifications::ExpiredRole).toBool() ||
            (!alsoCritical && isCritical(index))) {
            continue;
        }
        m_all.setData(index, true, Notifications::DismissedRole);
        if (!isJob(index) && !isCritical(index)) {
            // The toast stopped the library's own timeout.
            m_all.startTimeout(index);
        }
    }
}

void NotificationCenter::onAdded(const QModelIndex & /*parent*/, int first, int last)
{
    for (int row = first; row <= last; ++row) {
        const QModelIndex index = m_all.index(row, 0);
        if (isJob(index)) {
            continue;
        }
        if (isCritical(index)) {
            m_all.stopTimeout(index); // It stays until someone reacts.
        }
        if (!Server::self().inhibited() || isCritical(index)) {
            m_all.playSoundHint(index);
        }
    }
    if (m_historyOpen) {
        // The other models may not know the new row yet.
        QMetaObject::invokeMethod(
            this,
            [this] {
                if (m_historyOpen) {
                    hideToasts(true);
                    markAllRead();
                }
            },
            Qt::QueuedConnection);
    }
}

bool NotificationCenter::isInHistory(const QModelIndex &index) const
{
    const QString application = index.data(Notifications::DesktopEntryRole).toString();
    const QString service = index.data(Notifications::NotifyRcNameRole).toString();
    return !index.data(Notifications::TransientRole).toBool() &&
           !m_grouped.blacklistedDesktopEntries().contains(application) &&
           !m_grouped.blacklistedNotifyRcNames().contains(service) &&
           m_grouped.urgencies().testAnyFlag(Notifications::Urgency(index.data(Notifications::UrgencyRole).toInt()));
}

void NotificationCenter::recount()
{
    int unread = 0;
    QSet<uint> known;
    for (int row = 0; row < m_all.rowCount(); ++row) {
        const QModelIndex index = m_all.index(row, 0);
        const uint id = index.data(Notifications::IdRole).toUInt();
        if (isJob(index) || !m_unreadIds.contains(id)) {
            continue;
        }
        known.insert(id);
        if (isInHistory(index)) {
            ++unread;
        }
    }
    m_unreadIds = known; // Forgets those that were removed.
    if (m_unread != unread) {
        m_unread = unread;
        Q_EMIT unreadChanged();
    }

    // The library counts before it limits the list. It counts what arrived
    // during an inhibition as expired, also if a toast shows it.
    const int waiting =
        qMax(0, m_popups.activeNotificationsCount() + m_popups.expiredNotificationsCount() - m_popups.rowCount());
    if (m_waiting != waiting) {
        m_waiting = waiting;
        Q_EMIT waitingChanged();
    }
}

QString NotificationCenter::timeText(const QDateTime &time, const QDateTime &now)
{
    return nexus::timeText(time, now);
}

QUrl NotificationCenter::safeLink(const QString &link, bool job)
{
    return nexus::isSafeLink(link, job ? nexus::LinkPolicy::WebAndFiles : nexus::LinkPolicy::WebOnly) ? QUrl(link)
                                                                                                      : QUrl();
}
