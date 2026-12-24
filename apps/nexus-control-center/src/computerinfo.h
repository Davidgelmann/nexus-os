#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QString>

/// Facts that every computer can tell without the Hardware service.
class ComputerInfo : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString name READ name CONSTANT)
    /// Maker and model, or empty when the firmware does not tell.
    Q_PROPERTY(QString model READ model CONSTANT)
    Q_PROPERTY(QString system READ system CONSTANT)
    Q_PROPERTY(QString kernel READ kernel CONSTANT)

public:
    using QObject::QObject;

    [[nodiscard]] static QString name();
    [[nodiscard]] static QString model();
    [[nodiscard]] static QString system();
    [[nodiscard]] static QString kernel();
};

/// Joins maker and model from the firmware. Placeholders that makers forget to
/// fill in count as empty.
QString joinModel(const QString &vendor, const QString &product);
