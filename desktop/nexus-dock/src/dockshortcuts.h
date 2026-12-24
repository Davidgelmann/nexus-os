#pragma once

#include <QObject>
#include <QQmlEngine>

/// Meta+1 to Meta+9, registered with KWin through KGlobalAccel. The user can
/// change them like every other global shortcut.
class DockShortcuts : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    static constexpr int Count = 9;

    explicit DockShortcuts(QObject *parent = nullptr);

Q_SIGNALS:
    /// `slot` counts from 0.
    void activated(int slot);
};
