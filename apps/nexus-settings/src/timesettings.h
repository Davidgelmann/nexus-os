#pragma once

#include "systemservice.h"

#include <QStringList>
#include <QVariantList>

/// Time zone and clock, through org.freedesktop.timedate1.
class TimeSettings : public SystemService
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString timeZone READ timeZone NOTIFY valuesChanged)
    Q_PROPERTY(bool automatic READ automatic NOTIFY valuesChanged)
    /// A time service is installed, so `automatic` can be changed.
    Q_PROPERTY(bool canBeAutomatic READ canBeAutomatic NOTIFY valuesChanged)
    Q_PROPERTY(bool synchronized READ synchronized NOTIFY valuesChanged)
    /// { value, label, detail } of every time zone, after loadTimeZones().
    Q_PROPERTY(QVariantList timeZones READ timeZones NOTIFY timeZonesChanged)

public:
    explicit TimeSettings(QObject *parent = nullptr);
    explicit TimeSettings(const QDBusConnection &bus, QObject *parent = nullptr);

    [[nodiscard]] QString timeZone() const { return value(QStringLiteral("Timezone")).toString(); }
    [[nodiscard]] bool automatic() const { return value(QStringLiteral("NTP")).toBool(); }
    [[nodiscard]] bool canBeAutomatic() const { return value(QStringLiteral("CanNTP")).toBool(); }
    [[nodiscard]] bool synchronized() const { return value(QStringLiteral("NTPSynchronized")).toBool(); }
    [[nodiscard]] QVariantList timeZones() const { return m_timeZones; }

    Q_INVOKABLE void loadTimeZones();
    Q_INVOKABLE void setTimeZone(const QString &timeZone);
    Q_INVOKABLE void setAutomatic(bool automatic);
    /// Sets the clock from a local date "2026-12-24" and time "18:30".
    /// `failed` tells about a value that is not a date or time.
    Q_INVOKABLE void setClock(const QString &date, const QString &time);
    Q_INVOKABLE [[nodiscard]] static bool isValidClock(const QString &date, const QString &time);

    /// The current time in the chosen zone, in the wording of the language.
    Q_INVOKABLE [[nodiscard]] QString timeText() const;
    Q_INVOKABLE [[nodiscard]] QString dateText() const;
    Q_INVOKABLE [[nodiscard]] QString isoDate() const;
    Q_INVOKABLE [[nodiscard]] QString isoTime() const;

Q_SIGNALS:
    void timeZonesChanged();

private:
    [[nodiscard]] QDateTime now() const;

    QVariantList m_timeZones;
    bool m_loading = false;
};
