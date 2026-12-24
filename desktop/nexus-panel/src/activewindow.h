#pragma once

#include <QObject>
#include <QPersistentModelIndex>
#include <QQmlEngine>
#include <QString>

#include <taskmanager/tasksmodel.h>
#include <taskmanager/virtualdesktopinfo.h>

/// The window that the user works with.
///
/// While a popup of the shell has the keyboard, no window is active. This
/// keeps the last one as long as it is still visible, because it gets the
/// focus back when the popup closes.
class ActiveWindow : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool available READ available NOTIFY changed)
    /// Name of the application, or the window title if it is unknown.
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(bool maximized READ maximized NOTIFY changed)
    Q_PROPERTY(bool canMinimize READ canMinimize NOTIFY changed)
    Q_PROPERTY(bool canMaximize READ canMaximize NOTIFY changed)
    Q_PROPERTY(bool canClose READ canClose NOTIFY changed)

public:
    explicit ActiveWindow(QObject *parent = nullptr);

    [[nodiscard]] bool available() const { return m_state.available; }
    [[nodiscard]] QString name() const { return m_state.name; }
    [[nodiscard]] QString title() const { return m_state.title; }
    [[nodiscard]] bool maximized() const { return m_state.maximized; }
    [[nodiscard]] bool canMinimize() const { return m_state.canMinimize; }
    [[nodiscard]] bool canMaximize() const { return m_state.canMaximize; }
    [[nodiscard]] bool canClose() const { return m_state.canClose; }

    Q_INVOKABLE void minimize();
    Q_INVOKABLE void toggleMaximized();
    Q_INVOKABLE void close();

Q_SIGNALS:
    void changed();

private:
    struct State {
        bool available = false;
        QString name;
        QString title;
        bool maximized = false;
        bool canMinimize = false;
        bool canMaximize = false;
        bool canClose = false;

        bool operator==(const State &) const = default;
    };

    void update();
    [[nodiscard]] bool isVisible(const QModelIndex &task) const;

    TaskManager::TasksModel m_tasks;
    TaskManager::VirtualDesktopInfo m_desktops;
    QPersistentModelIndex m_task;
    State m_state;
};
