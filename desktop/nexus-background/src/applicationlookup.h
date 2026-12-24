#pragma once

#include <QObject>
#include <QQmlEngine>

/// Tells which applications exist, so the menu offers only those that start.
class ApplicationLookup : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    /// The first of these desktop file IDs that is installed, or empty.
    Q_INVOKABLE [[nodiscard]] QString firstInstalled(const QStringList &desktopIds) const;
};
