#include "localesettings.h"

#include <QDate>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace
{

// What glibc uses for dates, numbers and money instead of LANG.
QStringList formatVariables()
{
    return {u"LC_ADDRESS"_s, u"LC_MEASUREMENT"_s, u"LC_MONETARY"_s,  u"LC_NAME"_s,
            u"LC_NUMERIC"_s, u"LC_PAPER"_s,       u"LC_TELEPHONE"_s, u"LC_TIME"_s};
}

} // namespace

LocaleSettings::LocaleSettings(QObject *parent)
    : LocaleSettings(QDBusConnection::systemBus(), parent)
{
}

LocaleSettings::LocaleSettings(const QDBusConnection &bus, QObject *parent)
    : SystemService(bus, {.name = u"org.freedesktop.locale1"_s, .path = u"/org/freedesktop/locale1"_s}, parent)
{
}

QString LocaleSettings::variable(const QString &name) const
{
    const QStringList assignments = value(u"Locale"_s).toStringList();
    for (const QString &assignment : assignments) {
        if (assignment.section(u'=', 0, 0) == name) {
            return assignment.section(u'=', 1);
        }
    }
    return {};
}

QString LocaleSettings::language() const
{
    return variable(u"LANG"_s);
}

QString LocaleSettings::formats() const
{
    const QString formats = variable(u"LC_TIME"_s);
    return formats.isEmpty() ? language() : formats;
}

bool LocaleSettings::isLocaleName(const QString &locale)
{
    static const QRegularExpression pattern(u"^[a-z]{2,3}(_[A-Z]{2,3})?(\\.[A-Za-z0-9-]+)?(@[a-z]+)?\\z"_s);
    return pattern.match(locale).hasMatch();
}

QStringList LocaleSettings::parseLocales(const QByteArray &output)
{
    QStringList result;
    const QStringList lines = QString::fromUtf8(output).split(u'\n', Qt::SkipEmptyParts);
    for (QString line : lines) {
        line = line.trimmed();
        // `locale -a` writes "utf8", configuration files write "UTF-8". Other
        // encodings are for old programs only.
        line.replace(".utf8"_L1, ".UTF-8"_L1);
        if (line.contains(".UTF-8"_L1) && isLocaleName(line) && !result.contains(line)) {
            result.append(line);
        }
    }
    return result;
}

void LocaleSettings::loadLocales()
{
    if (m_loading || !m_locales.isEmpty()) {
        return;
    }
    m_loading = true;
    auto *process = new QProcess(this);
    const auto finish = [this, process] {
        m_loading = false;
        m_locales.clear();
        QStringList names = parseLocales(process->readAllStandardOutput());
        // The current ones have a place in the list even if they were removed.
        for (const QString &current : {language(), formats()}) {
            if (!current.isEmpty() && !names.contains(current)) {
                names.append(current);
            }
        }
        for (const QString &name : names) {
            m_locales.append(QVariantMap{
                {u"value"_s, name}, {u"label"_s, describe(name)}, {u"detail"_s, QLocale(name).nativeLanguageName()}});
        }
        std::ranges::sort(m_locales, [](const QVariant &left, const QVariant &right) {
            return left.toMap()
                       .value(u"label"_s)
                       .toString()
                       .localeAwareCompare(right.toMap().value(u"label"_s).toString()) < 0;
        });
        process->deleteLater();
        Q_EMIT localesChanged();
    };
    connect(process, &QProcess::finished, this, finish);
    connect(process, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            finish();
        }
    });
    process->start(u"locale"_s, {u"-a"_s});
}

void LocaleSettings::setLanguage(const QString &locale)
{
    if (!isLocaleName(locale) || locale == language()) {
        return;
    }
    // The service drops every variable that is not in the new list.
    QStringList assignments{"LANG="_L1 + locale};
    const QStringList current = value(u"Locale"_s).toStringList();
    for (const QString &assignment : current) {
        const QString name = assignment.section(u'=', 0, 0);
        // The others would keep the old language, because they are stronger than LANG.
        if (name != "LANG"_L1 && name != "LANGUAGE"_L1 && name != "LC_MESSAGES"_L1) {
            assignments.append(assignment);
        }
    }
    change(u"SetLocale"_s, {assignments, true});
}

void LocaleSettings::setFormats(const QString &locale)
{
    if (!isLocaleName(locale) || locale == formats()) {
        return;
    }
    QStringList assignments;
    const QStringList current = value(u"Locale"_s).toStringList();
    for (const QString &assignment : current) {
        if (!formatVariables().contains(assignment.section(u'=', 0, 0))) {
            assignments.append(assignment);
        }
    }
    if (locale != language()) {
        for (const QString &name : formatVariables()) {
            assignments.append(name + u'=' + locale);
        }
    }
    change(u"SetLocale"_s, {assignments, true});
}

QString LocaleSettings::describe(const QString &locale)
{
    const QLocale known(locale);
    if (known.language() == QLocale::C) {
        return locale;
    }
    QString text = QLocale::languageToString(known.language());
    if (locale.contains(u'_')) {
        text += " (%1)"_L1.arg(QLocale::territoryToString(known.territory()));
    }
    const QString variant = locale.section(u'@', 1);
    return variant.isEmpty() ? text : text + ", "_L1 + variant;
}

QString LocaleSettings::example(const QString &locale)
{
    const QLocale known(locale);
    return u"%1 · %2 · %3"_s.arg(known.toString(QDate::currentDate(), QLocale::ShortFormat),
                                 known.toString(1234.5, 'f', 2), known.toCurrencyString(9.99));
}
