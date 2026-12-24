#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QVariantList>

/// Names and icons of installed applications, for the dock's list.
class InstalledApplications : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    using QObject::QObject;

    /// { id, name, icon, installed } for each desktop file ID, in this order.
    Q_INVOKABLE [[nodiscard]] static QVariantList describe(const QStringList &ids);
    /// { value, label, icon } of every application in the launcher that is not in
    /// `without`, sorted by name.
    Q_INVOKABLE [[nodiscard]] static QVariantList list(const QStringList &without);
};
