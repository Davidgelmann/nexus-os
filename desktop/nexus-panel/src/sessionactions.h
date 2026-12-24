#pragma once

#include <QDBusServiceWatcher>
#include <QObject>
#include <QQmlEngine>

/// Locks the screen and ends the session through Plasma's own services, so
/// open applications can still save their work. Sleep, restart and shut down
/// belong to the Power service, not here.
class SessionActions : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool canLock READ canLock NOTIFY changed)
    Q_PROPERTY(bool canLogOut READ canLogOut NOTIFY changed)

public:
    explicit SessionActions(QObject *parent = nullptr);

    [[nodiscard]] bool canLock() const { return m_lock; }
    [[nodiscard]] bool canLogOut() const { return m_shutdown || m_prompt; }

    Q_INVOKABLE void lock();
    /// Does not ask. The caller does that first.
    Q_INVOKABLE void logOut();

Q_SIGNALS:
    void changed();

private:
    void refresh();
    void call(const QString &service, const QString &path, const QString &interface, const QString &method);

    bool m_lock = false;
    bool m_shutdown = false;
    bool m_prompt = false;
    QDBusServiceWatcher m_watcher;
};
