#include "dockmodel.h"

#include "pinnedapps.h"

#include <KSycoca>
#include <KWindowSystem>

#include <QQuickWindow>
#include <QScreen>

#include <abstracttasksmodel.h>
#include <tasksmodel.h>
#include <virtualdesktopinfo.h>

#include <algorithm>

using namespace Qt::StringLiterals;
using TaskManager::AbstractTasksModel;

namespace
{

std::unique_ptr<TaskManager::TasksModel> createTasksModel()
{
    using TaskManager::TasksModel;
    auto model = std::make_unique<TasksModel>();
    model->setGroupMode(TasksModel::GroupApplications);
    model->setSortMode(TasksModel::SortManual);
    model->setSeparateLaunchers(false);
    model->setLaunchInPlace(true);
    model->setHideActivatedLaunchers(true);
    return model;
}

QString applicationKey(const QModelIndex &task, const QString &desktopId)
{
    if (!desktopId.isEmpty()) {
        return desktopId;
    }
    // A program without a desktop file. The prefix keeps it apart from one.
    const QString appId = task.data(AbstractTasksModel::AppId).toString();
    if (!appId.isEmpty()) {
        return "program:"_L1 + appId;
    }
    return "program:"_L1 + task.data(AbstractTasksModel::AppName).toString();
}

QString windowId(const QModelIndex &task)
{
    const QVariantList ids = task.data(AbstractTasksModel::WinIdList).toList();
    return ids.isEmpty() ? QString() : ids.first().toString();
}

} // namespace

DockModel::DockModel(QObject *parent)
    : QAbstractListModel(parent)
{
    auto tasks = createTasksModel();
    m_actions = tasks.get();
    m_tasks = tasks.get();
    m_ownedTasks = std::move(tasks);
    if (KWindowSystem::isPlatformWayland()) {
        m_desktops = std::make_unique<TaskManager::VirtualDesktopInfo>();
    }
    connectSource();
}

DockModel::DockModel(QAbstractItemModel *tasks, TaskManager::AbstractTasksModelIface *actions, QObject *parent)
    : QAbstractListModel(parent)
    , m_tasks(tasks)
    , m_actions(actions)
{
    connectSource();
}

DockModel::~DockModel() = default;

void DockModel::connectSource()
{
    // One change of a window causes several signals. Read once after them.
    m_syncTimer.setSingleShot(true);
    m_syncTimer.setInterval(0);
    connect(&m_syncTimer, &QTimer::timeout, this, &DockModel::sync);
    m_leaveTimer.setSingleShot(true);
    connect(&m_leaveTimer, &QTimer::timeout, this, &DockModel::removeLeaving);

    connect(m_tasks, &QAbstractItemModel::rowsInserted, this, &DockModel::scheduleSync);
    connect(m_tasks, &QAbstractItemModel::rowsRemoved, this, &DockModel::scheduleSync);
    connect(m_tasks, &QAbstractItemModel::rowsMoved, this, &DockModel::scheduleSync);
    connect(m_tasks, &QAbstractItemModel::dataChanged, this, &DockModel::scheduleSync);
    connect(m_tasks, &QAbstractItemModel::modelReset, this, &DockModel::scheduleSync);
    connect(m_tasks, &QAbstractItemModel::layoutChanged, this, &DockModel::scheduleSync);
    connect(KSycoca::self(), &KSycoca::databaseChanged, this, &DockModel::updatePins);
    scheduleSync();
}

int DockModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_entries.size());
}

QHash<int, QByteArray> DockModel::roleNames() const
{
    return {{KeyRole, "key"},           {NameRole, "name"},
            {IconRole, "icon"},         {PinnedRole, "pinned"},
            {SlotRole, "slot"},         {WindowCountRole, "windowCount"},
            {ActiveRole, "active"},     {MinimizedRole, "minimized"},
            {StartingRole, "starting"}, {AttentionRole, "attention"},
            {LeavingRole, "leaving"}};
}

QVariant DockModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Entry &entry = m_entries.at(index.row());
    const auto &windows = entry.windows;
    switch (role) {
    case KeyRole:
        return entry.key;
    case Qt::DisplayRole:
    case NameRole:
        return entry.name;
    case IconRole:
        return entry.icon;
    case PinnedRole:
        return entry.pinned;
    case SlotRole:
        return entry.slot;
    case WindowCountRole:
        return int(windows.size());
    case ActiveRole:
        return std::any_of(windows.cbegin(), windows.cend(), [](const Window &window) { return window.info.active; });
    case MinimizedRole:
        return !windows.isEmpty() && std::all_of(windows.cbegin(), windows.cend(),
                                                 [](const Window &window) { return window.info.minimized; });
    case StartingRole:
        return entry.starting;
    case AttentionRole:
        return std::any_of(windows.cbegin(), windows.cend(), [](const Window &window) { return window.attention; });
    case LeavingRole:
        return entry.leaving;
    default:
        return {};
    }
}

// Pinned applications

void DockModel::setPinnedApps(const QStringList &apps)
{
    if (m_storedPins == apps) {
        return;
    }
    m_storedPins = apps;
    // The positions of a drag that is going on no longer fit.
    m_move.reset();
    updatePins();
    Q_EMIT pinnedAppsChanged();
}

void DockModel::updatePins()
{
    QStringList installed;
    std::copy_if(m_storedPins.cbegin(), m_storedPins.cend(), std::back_inserter(installed), nexus::isInstalled);
    setShownPins(installed);
}

void DockModel::setShownPins(const QStringList &pins)
{
    // An application that is unpinned while it runs stays close to its place.
    for (const QString &app : std::as_const(m_shownPins)) {
        if (!pins.contains(app)) {
            m_runningOrder.removeAll(app);
            m_runningOrder.prepend(app);
        }
    }
    m_shownPins = pins;

    if (auto *tasks = qobject_cast<TaskManager::TasksModel *>(m_tasks)) {
        QStringList launchers;
        std::transform(pins.cbegin(), pins.cend(), std::back_inserter(launchers), nexus::launcherUrl);
        tasks->setLauncherList(launchers);
    }
    sync();
}

void DockModel::setPinned(const QString &key, bool pinned)
{
    const Entry *entry = find(key);
    if (entry == nullptr || entry->desktopId.isEmpty()) {
        return;
    }
    QStringList pins = m_shownPins;
    if (pinned && !pins.contains(key)) {
        pins.append(key);
    } else if (!pinned) {
        pins.removeAll(key);
    }
    const QStringList stored = nexus::mergePinnedApps(m_storedPins, m_shownPins, pins);
    // The settings answer with setPinnedApps().
    Q_EMIT pinnedAppsEdited(stored);
}

// Reading the tasks

QHash<QString, DockModel::Entry> DockModel::readTasks() const
{
    QHash<QString, Entry> entries;
    const auto readWindow = [](const QModelIndex &task) {
        Window window;
        window.index = task;
        window.info.id = windowId(task);
        window.info.title = task.data(Qt::DisplayRole).toString();
        window.info.active = task.data(AbstractTasksModel::IsActive).toBool();
        window.info.minimized = task.data(AbstractTasksModel::IsMinimized).toBool();
        window.info.maximized = task.data(AbstractTasksModel::IsMaximized).toBool();
        window.info.maximizable = task.data(AbstractTasksModel::IsMaximizable).toBool();
        window.info.desktopsChangeable = task.data(AbstractTasksModel::IsVirtualDesktopsChangeable).toBool();
        window.info.onAllDesktops = task.data(AbstractTasksModel::IsOnAllVirtualDesktops).toBool();
        const QVariantList desktops = task.data(AbstractTasksModel::VirtualDesktops).toList();
        for (const QVariant &desktop : desktops) {
            window.info.desktops.append(desktop.toString());
        }
        window.attention = task.data(AbstractTasksModel::IsDemandingAttention).toBool();
        window.lastActivated = task.data(AbstractTasksModel::LastActivated);
        window.screen = task.data(AbstractTasksModel::ScreenGeometry).toRect();
        return window;
    };

    for (int row = 0; row < m_tasks->rowCount(); ++row) {
        const QModelIndex task = m_tasks->index(row, 0);
        const QString desktopId = nexus::desktopId(task.data(AbstractTasksModel::LauncherUrlWithoutIcon).toUrl());
        const QString key = applicationKey(task, desktopId);
        Entry &entry = entries[key];
        const bool isGroup = task.data(AbstractTasksModel::IsGroupParent).toBool();
        const bool isWindow = isGroup || task.data(AbstractTasksModel::IsWindow).toBool();
        if (entry.key.isEmpty() || isWindow) {
            entry.key = key;
            entry.desktopId = desktopId;
            entry.task = task;
            entry.name = task.data(AbstractTasksModel::AppName).toString();
            if (entry.name.isEmpty()) {
                entry.name = task.data(Qt::DisplayRole).toString();
            }
            entry.icon = task.data(Qt::DecorationRole).value<QIcon>();
            entry.canLaunch = task.data(AbstractTasksModel::CanLaunchNewInstance).toBool() ||
                              task.data(AbstractTasksModel::IsLauncher).toBool();
        }
        entry.starting = entry.starting || task.data(AbstractTasksModel::IsStartup).toBool();
        if (isGroup) {
            for (int child = 0; child < m_tasks->rowCount(task); ++child) {
                entry.windows.append(readWindow(m_tasks->index(child, 0, task)));
            }
        } else if (isWindow) {
            entry.windows.append(readWindow(task));
        }
    }
    return entries;
}

QStringList DockModel::orderKeys(const QHash<QString, Entry> &tasks)
{
    QStringList order;
    for (const QString &app : std::as_const(m_shownPins)) {
        if (tasks.contains(app)) {
            order.append(app);
        }
    }
    m_pinnedCount = int(order.size());

    m_runningOrder.removeIf([&tasks](const QString &key) { return !tasks.contains(key); });
    // New ones in the order of the tasks, because a hash has none.
    for (int row = 0; row < m_tasks->rowCount(); ++row) {
        const QModelIndex task = m_tasks->index(row, 0);
        const QString key =
            applicationKey(task, nexus::desktopId(task.data(AbstractTasksModel::LauncherUrlWithoutIcon).toUrl()));
        if (!m_runningOrder.contains(key) && !m_shownPins.contains(key)) {
            m_runningOrder.append(key);
        }
    }
    for (const QString &key : std::as_const(m_runningOrder)) {
        const Entry task = tasks.value(key);
        // A launcher that was just unpinned can still be there for a moment.
        const bool running = !task.windows.isEmpty() || task.starting;
        if (running && !order.contains(key)) {
            order.append(key);
        }
    }
    m_runningCount = int(order.size()) - m_pinnedCount;
    return order;
}

void DockModel::sync()
{
    m_syncTimer.stop();
    const int oldPinned = m_pinnedCount;
    const int oldRunning = m_runningCount;
    const QHash<QString, Entry> tasks = readTasks();
    applyOrder(orderKeys(tasks), tasks);
    if (oldPinned != m_pinnedCount || oldRunning != m_runningCount) {
        Q_EMIT countsChanged();
    }
}

void DockModel::applyOrder(const QStringList &order, const QHash<QString, Entry> &tasks)
{
    // Entries that are gone stay behind their neighbour until they are faded.
    QStringList target = order;
    bool startsLeaving = false;
    for (int row = 0; row < m_entries.size(); ++row) {
        if (order.contains(m_entries.at(row).key)) {
            continue;
        }
        const qsizetype before = row == 0 ? -1 : target.indexOf(m_entries.at(row - 1).key);
        target.insert(before + 1, m_entries.at(row).key);
        startsLeaving = startsLeaving || !m_entries.at(row).leaving;
    }
    if (startsLeaving) {
        m_leaveTimer.start(m_leaveDuration);
    }

    for (int row = 0; row < target.size(); ++row) {
        const QString &key = target.at(row);
        const int current = rowOf(key);
        const int slot = int(order.indexOf(key));
        if (current < 0) {
            Entry entry = tasks.value(key);
            entry.pinned = m_shownPins.contains(key);
            entry.slot = slot;
            beginInsertRows({}, row, row);
            m_entries.insert(row, entry);
            endInsertRows();
            Q_EMIT windowsChanged(key);
            continue;
        }
        if (current != row) {
            beginMoveRows({}, current, current, {}, row);
            m_entries.move(current, row);
            endMoveRows();
        }
        Entry entry = m_entries.at(row);
        if (slot < 0) {
            entry.leaving = true;
            entry.slot = -1;
            entry.starting = false;
            entry.windows.clear();
        } else {
            entry = tasks.value(key);
            entry.pinned = m_shownPins.contains(key);
            entry.slot = slot;
        }
        updateEntry(row, entry);
    }
}

void DockModel::updateEntry(int row, Entry entry)
{
    const QModelIndex changed = index(row);
    const QHash<int, QByteArray> roles = roleNames();
    QHash<int, QVariant> before;
    for (auto role = roles.cbegin(); role != roles.cend(); ++role) {
        before.insert(role.key(), data(changed, role.key()));
    }
    const qint64 oldIcon = m_entries.at(row).icon.cacheKey();
    const bool windowsDiffer = m_entries.at(row).windows != entry.windows;
    m_entries[row] = std::move(entry);

    QList<int> different;
    for (auto role = roles.cbegin(); role != roles.cend(); ++role) {
        const bool same = role.key() == IconRole ? oldIcon == m_entries.at(row).icon.cacheKey()
                                                 : before.value(role.key()) == data(changed, role.key());
        if (!same) {
            different.append(role.key());
        }
    }
    if (!different.isEmpty()) {
        Q_EMIT dataChanged(changed, changed, different);
    }
    if (windowsDiffer) {
        Q_EMIT windowsChanged(m_entries.at(row).key);
    }
}

void DockModel::removeLeaving()
{
    for (int row = int(m_entries.size()) - 1; row >= 0; --row) {
        if (m_entries.at(row).leaving) {
            beginRemoveRows({}, row, row);
            m_entries.removeAt(row);
            endRemoveRows();
        }
    }
}

void DockModel::setLeaveDuration(int milliseconds)
{
    if (m_leaveDuration == milliseconds) {
        return;
    }
    m_leaveDuration = std::max(0, milliseconds);
    Q_EMIT leaveDurationChanged();
}

int DockModel::rowOf(const QString &key) const
{
    const auto entry =
        std::find_if(m_entries.cbegin(), m_entries.cend(), [&key](const Entry &item) { return item.key == key; });
    return entry == m_entries.cend() ? -1 : int(entry - m_entries.cbegin());
}

const DockModel::Entry *DockModel::find(const QString &key) const
{
    const int row = rowOf(key);
    return row < 0 || m_entries.at(row).leaving ? nullptr : &m_entries.at(row);
}

QString DockModel::keyAt(int slot) const
{
    const auto entry =
        std::find_if(m_entries.cbegin(), m_entries.cend(), [slot](const Entry &item) { return item.slot == slot; });
    return slot < 0 || entry == m_entries.cend() ? QString() : entry->key;
}

QString DockModel::nameAt(int slot) const
{
    const Entry *entry = find(keyAt(slot));
    return entry == nullptr ? QString() : entry->name;
}

// Actions

void DockModel::activateWindow(const Window &window)
{
    m_actions->requestActivate(window.index);
}

void DockModel::activate(const QString &key)
{
    const Entry *entry = find(key);
    if (entry == nullptr) {
        return;
    }
    const QList<Window> &windows = entry->windows;
    if (windows.isEmpty()) {
        // A second click while the program starts must not start it twice.
        if (!entry->starting) {
            m_actions->requestActivate(entry->task);
        }
        return;
    }
    const auto urgent =
        std::find_if(windows.cbegin(), windows.cend(), [](const Window &window) { return window.attention; });
    if (urgent != windows.cend() && !urgent->info.active) {
        activateWindow(*urgent);
        return;
    }
    const bool active =
        std::any_of(windows.cbegin(), windows.cend(), [](const Window &window) { return window.info.active; });
    if (!active) {
        const auto recent =
            std::max_element(windows.cbegin(), windows.cend(), [](const Window &left, const Window &right) {
                return QVariant::compare(left.lastActivated, right.lastActivated) == QPartialOrdering::Less;
            });
        activateWindow(*recent);
    } else if (windows.size() == 1) {
        m_actions->requestToggleMinimized(windows.first().index);
    } else {
        cycle(key, 1);
    }
}

void DockModel::cycle(const QString &key, int step)
{
    const Entry *entry = find(key);
    if (entry == nullptr || entry->windows.isEmpty() || step == 0) {
        return;
    }
    const QList<Window> &windows = entry->windows;
    const auto active =
        std::find_if(windows.cbegin(), windows.cend(), [](const Window &window) { return window.info.active; });
    qsizetype next = step > 0 ? 0 : windows.size() - 1;
    if (active != windows.cend()) {
        next = (active - windows.cbegin() + (step > 0 ? 1 : windows.size() - 1)) % windows.size();
    }
    if (!windows.at(next).info.active) {
        activateWindow(windows.at(next));
    }
}

void DockModel::newInstance(const QString &key)
{
    const Entry *entry = find(key);
    if (entry != nullptr && entry->canLaunch) {
        m_actions->requestNewInstance(entry->task);
    }
}

void DockModel::openUrls(const QString &key, const QList<QUrl> &urls)
{
    const Entry *entry = find(key);
    if (entry != nullptr && !urls.isEmpty()) {
        m_actions->requestOpenUrls(entry->task, urls);
    }
}

QList<DockMenuEntry> DockModel::menu(const QString &key) const
{
    const Entry *entry = find(key);
    if (entry == nullptr) {
        return {};
    }
    nexus::MenuRequest request{.desktopId = entry->desktopId,
                               .pinned = entry->pinned,
                               .canLaunch = entry->canLaunch,
                               .windows = {},
                               .desktops = {}};
    for (const Window &window : entry->windows) {
        request.windows.append(window.info);
    }
    if (m_desktops) {
        const QVariantList ids = m_desktops->desktopIds();
        const QStringList names = m_desktops->desktopNames();
        for (qsizetype i = 0; i < std::min(ids.size(), names.size()); ++i) {
            request.desktops.append({.id = ids.at(i).toString(), .name = names.at(i)});
        }
    }
    return nexus::buildMenu(request);
}

void DockModel::trigger(const QString &key, const QString &action, const QString &argument)
{
    const Entry *found = find(key);
    if (found == nullptr) {
        return;
    }
    // A copy, because closing a window can change the entry on the way.
    const Entry entry = *found;
    if (action == "window"_L1) {
        const auto window = std::find_if(entry.windows.cbegin(), entry.windows.cend(),
                                         [&argument](const Window &item) { return item.info.id == argument; });
        if (window != entry.windows.cend()) {
            activateWindow(*window);
        }
    } else if (action == "application"_L1) {
        Q_EMIT applicationActionRequested(entry.desktopId, argument);
    } else if (action == "new"_L1) {
        newInstance(key);
    } else if (action == "pin"_L1) {
        setPinned(key, !entry.pinned);
    } else if (action == "minimize"_L1 || action == "restore"_L1) {
        for (const Window &window : entry.windows) {
            if (window.info.minimized == (action == "restore"_L1)) {
                m_actions->requestToggleMinimized(window.index);
            }
        }
    } else if (action == "maximize"_L1 && !entry.windows.isEmpty()) {
        m_actions->requestToggleMaximized(entry.windows.first().index);
    } else if (action == "desktop"_L1) {
        const QVariantList desktops = argument.isEmpty() ? QVariantList() : QVariantList{argument};
        for (const Window &window : entry.windows) {
            m_actions->requestVirtualDesktops(window.index, desktops);
        }
    } else if (action == "close"_L1) {
        for (const Window &window : entry.windows) {
            m_actions->requestClose(window.index);
        }
    }
}

// Reordering

void DockModel::beginMove(const QString &key)
{
    if (find(key) != nullptr) {
        m_move = Move{.pins = m_shownPins, .running = m_runningOrder, .wasPinned = m_shownPins.contains(key)};
    }
}

void DockModel::moveTo(const QString &key, int slot)
{
    const Entry *entry = find(key);
    if (!m_move || entry == nullptr || entry->slot == slot) {
        return;
    }
    QStringList pins;
    QStringList running;
    for (const Entry &other : std::as_const(m_entries)) {
        if (!other.leaving && other.key != key) {
            (other.pinned ? pins : running).append(other.key);
        }
    }
    // A pinned application without an entry must not get lost.
    for (const QString &app : std::as_const(m_shownPins)) {
        if (app != key && rowOf(app) < 0) {
            pins.append(app);
        }
    }
    const int pinCount = int(pins.size());
    // Only applications with a desktop file can be started again, so only
    // those can be pinned.
    if (m_move->wasPinned || (slot < pinCount && !entry->desktopId.isEmpty())) {
        pins.insert(std::clamp(slot, 0, pinCount), key);
    } else {
        running.insert(std::clamp(slot - pinCount, 0, int(running.size())), key);
    }
    m_shownPins = pins;
    m_runningOrder = running;
    sync();
}

void DockModel::finishMove(bool keep)
{
    const std::optional<Move> move = std::exchange(m_move, std::nullopt);
    if (!move) {
        return;
    }
    const QStringList pins = m_shownPins;
    if (!keep || pins == move->pins) {
        if (!keep) {
            m_shownPins = move->pins;
            m_runningOrder = move->running;
        }
        sync();
        return;
    }
    Q_EMIT pinnedAppsEdited(nexus::mergePinnedApps(m_storedPins, move->pins, pins));
}

void DockModel::publishGeometry(const QString &key, QQuickItem *icon)
{
    const Entry *entry = find(key);
    if (entry == nullptr || icon == nullptr || icon->window() == nullptr || icon->window()->screen() == nullptr) {
        return;
    }
    const QRect rect = icon->mapRectToScene(icon->boundingRect()).toAlignedRect();
    const QRect screen = icon->window()->screen()->geometry();
    for (const Window &window : entry->windows) {
        if (!window.screen.isValid() || window.screen == screen) {
            m_actions->requestPublishDelegateGeometry(window.index, rect, icon);
        }
    }
}
