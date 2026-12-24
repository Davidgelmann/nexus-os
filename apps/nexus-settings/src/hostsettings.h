#pragma once

#include "systemservice.h"

/// The computer's name, through org.freedesktop.hostname1.
class HostSettings : public SystemService
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString name READ name NOTIFY valuesChanged)

public:
    explicit HostSettings(QObject *parent = nullptr);
    explicit HostSettings(const QDBusConnection &bus, QObject *parent = nullptr);

    [[nodiscard]] QString name() const;
    /// Letters, digits and hyphens, at most 63, with no hyphen at the ends.
    Q_INVOKABLE [[nodiscard]] static bool isValidName(const QString &name);
    Q_INVOKABLE void setName(const QString &name);
};
