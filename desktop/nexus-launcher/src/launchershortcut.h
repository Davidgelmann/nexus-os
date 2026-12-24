#pragma once

#include <QAction>
#include <QObject>
#include <QQmlEngine>

/// The global shortcut that opens the launcher: the Meta key alone, or
/// Meta+Space. KWin handles it through KGlobalAccel, and the user can change it
/// in the system settings.
class LauncherShortcut : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit LauncherShortcut(QObject *parent = nullptr);

Q_SIGNALS:
    void activated();

private:
    QAction m_action;
};
