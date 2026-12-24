#include "activewindow.h"

#include <taskmanager/abstracttasksmodel.h>

using Role = TaskManager::AbstractTasksModel::AdditionalRoles;

ActiveWindow::ActiveWindow(QObject *parent)
    : QObject(parent)
{
    // One entry for each window, not for each application.
    m_tasks.setGroupMode(TaskManager::TasksModel::GroupDisabled);
    m_tasks.setSortMode(TaskManager::TasksModel::SortDisabled);

    connect(&m_tasks, &TaskManager::TasksModel::activeTaskChanged, this, &ActiveWindow::update);
    connect(&m_tasks, &QAbstractItemModel::dataChanged, this, &ActiveWindow::update);
    connect(&m_tasks, &QAbstractItemModel::rowsInserted, this, &ActiveWindow::update);
    connect(&m_tasks, &QAbstractItemModel::rowsRemoved, this, &ActiveWindow::update);
    connect(&m_tasks, &QAbstractItemModel::modelReset, this, &ActiveWindow::update);
    connect(&m_desktops, &TaskManager::VirtualDesktopInfo::currentDesktopChanged, this, &ActiveWindow::update);
    update();
}

bool ActiveWindow::isVisible(const QModelIndex &task) const
{
    return task.data(Role::IsWindow).toBool() && !task.data(Role::IsMinimized).toBool() &&
           (task.data(Role::IsOnAllVirtualDesktops).toBool() ||
            task.data(Role::VirtualDesktops).toList().contains(m_desktops.currentDesktop()));
}

void ActiveWindow::update()
{
    const QModelIndex active = m_tasks.activeTask();
    if (active.isValid()) {
        m_task = active;
    } else if (m_task.isValid() && !isVisible(m_task)) {
        m_task = QPersistentModelIndex();
    }

    State state;
    if (m_task.isValid()) {
        state.available = true;
        state.title = m_task.data(Qt::DisplayRole).toString().simplified();
        state.name = m_task.data(Role::AppName).toString().simplified();
        if (state.name.isEmpty()) {
            state.name = state.title;
        }
        state.maximized = m_task.data(Role::IsMaximized).toBool();
        state.canMinimize = m_task.data(Role::IsMinimizable).toBool();
        state.canMaximize = m_task.data(Role::IsMaximizable).toBool();
        state.canClose = m_task.data(Role::IsClosable).toBool();
    }
    if (m_state != state) {
        m_state = state;
        Q_EMIT changed();
    }
}

void ActiveWindow::minimize()
{
    if (m_task.isValid() && !m_task.data(Role::IsMinimized).toBool()) {
        m_tasks.requestToggleMinimized(m_task);
    }
}

void ActiveWindow::toggleMaximized()
{
    if (m_task.isValid()) {
        m_tasks.requestToggleMaximized(m_task);
    }
}

void ActiveWindow::close()
{
    if (m_task.isValid()) {
        m_tasks.requestClose(m_task);
    }
}
