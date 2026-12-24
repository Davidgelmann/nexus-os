#pragma once

#include "dockmenu.h"

#include <QAbstractListModel>
#include <QIcon>
#include <QPersistentModelIndex>
#include <QQmlEngine>
#include <QQuickItem>
#include <QTimer>
#include <QUrl>

#include <memory>
#include <optional>

namespace TaskManager
{
class AbstractTasksModelIface;
class VirtualDesktopInfo;
} // namespace TaskManager

/// The entries of the dock: pinned applications in the user's order, then the
/// other running applications in the order in which they were started.
///
/// It sits on top of KDE's TasksModel. That model replaces the row of a
/// launcher by one for the starting program and later by one for its windows.
/// Here these are one entry that stays, so its icon stays too and can animate
/// from one state to the next.
class DockModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    /// Desktop file IDs from the settings. The model does not change this
    /// itself, it asks for a change with pinnedAppsEdited().
    Q_PROPERTY(QStringList pinnedApps READ pinnedApps WRITE setPinnedApps NOTIFY pinnedAppsChanged)
    /// Entries that are shown, without those that are leaving.
    Q_PROPERTY(int pinnedCount READ pinnedCount NOTIFY countsChanged)
    Q_PROPERTY(int runningCount READ runningCount NOTIFY countsChanged)
    /// How long a removed entry stays in the model as "leaving", in ms.
    Q_PROPERTY(int leaveDuration READ leaveDuration WRITE setLeaveDuration NOTIFY leaveDurationChanged)

public:
    enum Role {
        KeyRole = Qt::UserRole + 1, ///< Identifies the entry as long as it exists.
        NameRole,
        IconRole,
        PinnedRole,
        SlotRole, ///< Position among the shown entries.
        WindowCountRole,
        ActiveRole,
        MinimizedRole, ///< All windows are minimised.
        StartingRole,
        AttentionRole,
        LeavingRole,
    };
    Q_ENUM(Role)

    explicit DockModel(QObject *parent = nullptr);
    /// Uses `tasks` instead of a TasksModel. `actions` is the same object.
    DockModel(QAbstractItemModel *tasks, TaskManager::AbstractTasksModelIface *actions, QObject *parent = nullptr);
    ~DockModel() override;

    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] QStringList pinnedApps() const { return m_storedPins; }
    void setPinnedApps(const QStringList &apps);
    [[nodiscard]] int pinnedCount() const { return m_pinnedCount; }
    [[nodiscard]] int runningCount() const { return m_runningCount; }
    [[nodiscard]] int leaveDuration() const { return m_leaveDuration; }
    void setLeaveDuration(int milliseconds);

    /// The entry in this slot, or an empty string.
    Q_INVOKABLE [[nodiscard]] QString keyAt(int slot) const;
    Q_INVOKABLE [[nodiscard]] QString nameAt(int slot) const;

    /// Starts the application, or shows its window. With the window already
    /// active it is minimised, and with several windows the next one follows.
    Q_INVOKABLE void activate(const QString &key);
    Q_INVOKABLE void newInstance(const QString &key);
    /// Activates the next (1) or previous (-1) window.
    Q_INVOKABLE void cycle(const QString &key, int step);
    Q_INVOKABLE void openUrls(const QString &key, const QList<QUrl> &urls);

    Q_INVOKABLE [[nodiscard]] QList<DockMenuEntry> menu(const QString &key) const;
    /// Carries out an entry of menu(). Actions of the desktop file are not
    /// done here but reported with applicationActionRequested().
    Q_INVOKABLE void trigger(const QString &key, const QString &action, const QString &argument);

    /// Moves an entry while the user drags it. An application that is only
    /// running becomes pinned when it is dropped among the pinned ones.
    /// Nothing is saved before finishMove(true).
    Q_INVOKABLE void beginMove(const QString &key);
    Q_INVOKABLE void moveTo(const QString &key, int slot);
    Q_INVOKABLE void finishMove(bool keep);

    /// Tells KWin where the entry's icon is, for the minimise animation. Only
    /// windows on the icon's screen are updated.
    Q_INVOKABLE void publishGeometry(const QString &key, QQuickItem *icon);

Q_SIGNALS:
    void pinnedAppsChanged();
    void pinnedAppsEdited(const QStringList &apps);
    void countsChanged();
    void leaveDurationChanged();
    /// Windows came, went or changed screen. Publish the geometry again.
    void windowsChanged(const QString &key);
    void applicationActionRequested(const QString &desktopId, const QString &action);

private:
    struct Window {
        QPersistentModelIndex index;
        nexus::MenuWindow info;
        bool attention = false;
        QVariant lastActivated;
        QRect screen;

        bool operator==(const Window &) const = default;
    };
    struct Entry {
        QString key;
        QString desktopId;
        QString name;
        QIcon icon;
        QPersistentModelIndex task; ///< Row for actions on the application itself.
        QList<Window> windows;
        bool pinned = false;
        bool starting = false;
        bool canLaunch = false;
        bool leaving = false;
        int slot = -1;
    };

    void connectSource();
    void scheduleSync() { m_syncTimer.start(); }
    void sync();
    [[nodiscard]] QHash<QString, Entry> readTasks() const;
    [[nodiscard]] QStringList orderKeys(const QHash<QString, Entry> &tasks);
    void applyOrder(const QStringList &order, const QHash<QString, Entry> &tasks);
    void updateEntry(int row, Entry entry);
    void removeLeaving();
    void setShownPins(const QStringList &pins);
    void updatePins();
    void setPinned(const QString &key, bool pinned);
    void activateWindow(const Window &window);

    [[nodiscard]] int rowOf(const QString &key) const;
    [[nodiscard]] const Entry *find(const QString &key) const;

    std::unique_ptr<QAbstractItemModel> m_ownedTasks;
    QAbstractItemModel *m_tasks;
    TaskManager::AbstractTasksModelIface *m_actions;
    std::unique_ptr<TaskManager::VirtualDesktopInfo> m_desktops;

    QList<Entry> m_entries;
    QStringList m_storedPins; ///< As in the settings.
    QStringList m_shownPins;  ///< The installed ones, in the order shown.
    QStringList m_runningOrder;
    QTimer m_syncTimer;
    QTimer m_leaveTimer;
    int m_pinnedCount = 0;
    int m_runningCount = 0;
    int m_leaveDuration = 0;

    struct Move {
        QStringList pins;
        QStringList running;
        bool wasPinned = false;
    };
    std::optional<Move> m_move;
};
