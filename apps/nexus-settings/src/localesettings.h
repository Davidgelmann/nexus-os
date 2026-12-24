#pragma once

#include "systemservice.h"

#include <QVariantList>

/// System language and formats, through org.freedesktop.locale1. Changes take
/// effect at the next login.
class LocaleSettings : public SystemService
{
    Q_OBJECT
    QML_ELEMENT

    /// Locale of the language, for example "de_DE.UTF-8".
    Q_PROPERTY(QString language READ language NOTIFY valuesChanged)
    /// Locale of dates, numbers and money. Same as `language` unless set.
    Q_PROPERTY(QString formats READ formats NOTIFY valuesChanged)
    /// { value, label, detail } of every installed locale, after loadLocales().
    Q_PROPERTY(QVariantList locales READ locales NOTIFY localesChanged)

public:
    explicit LocaleSettings(QObject *parent = nullptr);
    explicit LocaleSettings(const QDBusConnection &bus, QObject *parent = nullptr);

    [[nodiscard]] QString language() const;
    [[nodiscard]] QString formats() const;
    [[nodiscard]] QVariantList locales() const { return m_locales; }

    /// Asks the program `locale` for the installed locales.
    Q_INVOKABLE void loadLocales();
    Q_INVOKABLE void setLanguage(const QString &locale);
    Q_INVOKABLE void setFormats(const QString &locale);
    /// "German (Germany)", or the locale itself if it is unknown.
    Q_INVOKABLE [[nodiscard]] static QString describe(const QString &locale);
    /// How a date, a number and an amount of money look.
    Q_INVOKABLE [[nodiscard]] static QString example(const QString &locale);

    /// Locales from the output of `locale -a`, without duplicates and "C".
    [[nodiscard]] static QStringList parseLocales(const QByteArray &output);

Q_SIGNALS:
    void localesChanged();

private:
    [[nodiscard]] QString variable(const QString &name) const;
    [[nodiscard]] static bool isLocaleName(const QString &locale);

    QVariantList m_locales;
    bool m_loading = false;
};
