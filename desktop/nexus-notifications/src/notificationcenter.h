#pragma once

#include "notificationlist.h"
#include "quiettimer.h"

#include <notificationmanager/notifications.h>
#include <notificationmanager/settings.h>

#include <QDBusServiceWatcher>
#include <QObject>
#include <QQmlEngine>
#include <QSet>
#include <QTimer>
#include <QWindow>

/// The notification service of the desktop. KDE's library speaks D-Bus with
/// the applications. This class decides what is shown as a toast, what is
/// unread and when the desktop stays quiet.
class NotificationCenter : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    /// Notifications that are shown as toasts now, at most `popupLimit`.
    Q_PROPERTY(NotificationList *popups READ popups CONSTANT)
    /// Everything that was not cleared yet, grouped by application.
    Q_PROPERTY(NotificationList *history READ history CONSTANT)
    Q_PROPERTY(int popupLimit READ popupLimit WRITE setPopupLimit NOTIFY popupLimitChanged)
    /// Number of notifications that wait for a free place.
    Q_PROPERTY(int waiting READ waiting NOTIFY waitingChanged)
    Q_PROPERTY(int unread READ unread NOTIFY unreadChanged)
    /// How long a toast stays if the application does not say, in milliseconds.
    Q_PROPERTY(int defaultTimeout READ defaultTimeout NOTIFY defaultTimeoutChanged)

    /// False if another program is the notification service.
    Q_PROPERTY(bool serverActive READ serverActive NOTIFY serverActiveChanged)
    /// Name of that other program.
    Q_PROPERTY(QString serverOwner READ serverOwner NOTIFY serverActiveChanged)

    /// The user's wish. Applications see the inhibition on D-Bus.
    Q_PROPERTY(bool doNotDisturb READ doNotDisturb WRITE setDoNotDisturb NOTIFY doNotDisturbChanged)
    Q_PROPERTY(QuietMode quietMode READ quietMode WRITE setQuietMode NOTIFY quietModeChanged)
    Q_PROPERTY(QDateTime quietEnd READ quietEnd NOTIFY quietModeChanged)
    /// Applications that asked for quiet, for example during a presentation.
    Q_PROPERTY(QStringList silencedBy READ silencedBy NOTIFY silencedByChanged)

    /// While the history is open it shows new notifications, not a toast.
    Q_PROPERTY(bool historyOpen READ historyOpen WRITE setHistoryOpen NOTIFY historyOpenChanged)
    /// Window that the user acts in. Wayland needs it to let an application
    /// come to the front after an action.
    Q_PROPERTY(QWindow *window READ window WRITE setWindow NOTIFY windowChanged)

public:
    enum QuietMode {
        UntilTurnedOff = QuietTimer::UntilTurnedOff,
        ForOneHour = QuietTimer::ForOneHour,
        UntilMorning = QuietTimer::UntilMorning
    };
    Q_ENUM(QuietMode)

    explicit NotificationCenter(QObject *parent = nullptr);
    ~NotificationCenter() override;

    [[nodiscard]] NotificationList *popups() { return &m_popupList; }
    [[nodiscard]] NotificationList *history() { return &m_historyList; }
    [[nodiscard]] int popupLimit() const { return m_popups.limit(); }
    void setPopupLimit(int limit);
    [[nodiscard]] int waiting() const { return m_waiting; }
    [[nodiscard]] int unread() const { return m_unread; }
    [[nodiscard]] int defaultTimeout() const { return m_settings.popupTimeout(); }
    [[nodiscard]] bool serverActive() const;
    [[nodiscard]] QString serverOwner() const { return m_serverOwner; }
    [[nodiscard]] bool doNotDisturb() const { return m_doNotDisturb; }
    void setDoNotDisturb(bool enabled);
    [[nodiscard]] QuietMode quietMode() const { return QuietMode(m_quietTimer.mode()); }
    void setQuietMode(QuietMode mode);
    [[nodiscard]] QDateTime quietEnd() const { return m_quietTimer.end(); }
    [[nodiscard]] QStringList silencedBy() const;
    [[nodiscard]] bool historyOpen() const { return m_historyOpen; }
    void setHistoryOpen(bool open);
    [[nodiscard]] QWindow *window() const { return m_popups.window(); }
    void setWindow(QWindow *window);

    Q_INVOKABLE void markAllRead();
    /// Text such as "5 min" for a time.
    Q_INVOKABLE [[nodiscard]] static QString timeText(const QDateTime &time, const QDateTime &now);
    /// The part of a link that the interface may open, or an empty address.
    Q_INVOKABLE [[nodiscard]] static QUrl safeLink(const QString &link, bool job);

Q_SIGNALS:
    void popupLimitChanged();
    void waitingChanged();
    void unreadChanged();
    void defaultTimeoutChanged();
    void serverActiveChanged();
    void doNotDisturbChanged();
    /// The chosen time is over. The owner of the setting turns it off.
    void doNotDisturbEnded();
    void quietModeChanged();
    void silencedByChanged();
    void historyOpenChanged();
    void windowChanged();

private:
    void applySettings();
    void applyInhibition();
    void updateServer();
    void recount();
    [[nodiscard]] bool isInHistory(const QModelIndex &index) const;
    void markUnread(uint id);
    void hideToasts(bool alsoCritical);
    void onAdded(const QModelIndex &parent, int first, int last);

    NotificationManager::Settings m_settings;
    // All three share the notifications and differ in what they filter.
    NotificationManager::Notifications m_all;
    NotificationManager::Notifications m_popups;
    NotificationManager::Notifications m_grouped;
    NotificationList m_popupList;
    NotificationList m_historyList;
    QuietTimer m_quietTimer;
    QTimer m_recountTimer;
    QDBusServiceWatcher m_serverWatcher;
    QString m_serverOwner;
    // By number and not by time, because the clock can be set back.
    QSet<uint> m_unreadIds;
    int m_waiting = 0;
    int m_unread = 0;
    bool m_doNotDisturb = false;
    bool m_historyOpen = false;
};
