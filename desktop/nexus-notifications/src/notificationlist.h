#pragma once

#include <QIdentityProxyModel>
#include <QQmlEngine>
#include <QUrl>

namespace NotificationManager
{
class Notifications;
}

/// One list of notifications and jobs for the interface. It wraps the model of
/// KDE's library: every role always has a value of the same type, text and
/// links are made safe, and actions take a row.
class NotificationList : public QIdentityProxyModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("NotificationCenter owns the lists")

    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role {
        GroupRole = Qt::UserRole + 1000, ///< The row is the heading of a group.
        GroupedRole,                     ///< The row belongs to a group.
        GroupCountRole,
        GroupHiddenRole, ///< How many of the group are not in the list now.
        GroupExpandedRole,
        KeyRole, ///< Number of the notification or job.
        JobRole,
        SummaryRole,
        BodyRole,
        SpokenRole, ///< The body without markup, for screen readers.
        AppNameRole,
        AppIconRole,
        OriginRole,
        IconRole,
        ImageRole,
        TimeRole,
        CriticalRole,
        TimeoutRole, ///< Milliseconds, 0 for never, -1 for the user's default.
        DefaultActionRole,
        ActionNamesRole,
        ActionLabelsRole,
        ReplyRole,
        ReplyLabelRole,
        ReplyHintRole,
        ReplySendRole,
        RunningRole,
        PausedRole,
        FailedRole,
        PercentRole,
        CanPauseRole,
        CanCancelRole,
        ResultRole ///< What a finished job made, if it can be opened.
    };
    Q_ENUM(Role)

    /// Does not take ownership.
    explicit NotificationList(NotificationManager::Notifications *notifications, QObject *parent = nullptr);

    [[nodiscard]] int count() const { return rowCount(); }

    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    /// The user is done with it. Works for a group too.
    Q_INVOKABLE void close(int row);
    /// The time is over. The notification stays in the history.
    Q_INVOKABLE void expire(int row);
    /// Ends the toast but keeps the notification with its actions.
    Q_INVOKABLE void dismiss(int row);
    Q_INVOKABLE void closeAll();
    Q_INVOKABLE void invokeDefault(int row);
    Q_INVOKABLE void invoke(int row, const QString &action);
    Q_INVOKABLE void reply(int row, const QString &text);
    /// Stops the library's own timeout while a toast counts the time.
    Q_INVOKABLE void holdTimeout(int row);
    Q_INVOKABLE void pauseJob(int row);
    Q_INVOKABLE void resumeJob(int row);
    Q_INVOKABLE void cancelJob(int row);
    Q_INVOKABLE void setGroupExpanded(int row, bool expanded);

Q_SIGNALS:
    void countChanged();

private:
    [[nodiscard]] QModelIndex sourceRow(int row) const;

    NotificationManager::Notifications *m_notifications;
};
