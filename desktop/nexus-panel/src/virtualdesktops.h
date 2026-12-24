#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QStringList>

#include <taskmanager/virtualdesktopinfo.h>

/// KWin's virtual desktops by position, starting at 0.
class VirtualDesktops : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int current READ current NOTIFY changed)
    Q_PROPERTY(QStringList names READ names NOTIFY changed)

public:
    explicit VirtualDesktops(QObject *parent = nullptr);

    [[nodiscard]] int count() const { return m_info.numberOfDesktops(); }
    /// -1 if it is unknown.
    [[nodiscard]] int current() const { return int(m_info.desktopIds().indexOf(m_info.currentDesktop())); }
    [[nodiscard]] QStringList names() const { return m_info.desktopNames(); }

    Q_INVOKABLE void activate(int index);
    /// Moves by `steps`. Stops at the ends unless KWin is set to wrap around.
    Q_INVOKABLE void step(int steps);

    /// The desktop that `steps` leads to.
    static int target(int current, int steps, int count, bool wrap);

Q_SIGNALS:
    void changed();

private:
    TaskManager::VirtualDesktopInfo m_info;
};
