#include "timesettings.h"

#include <QDBusMessage>
#include <QDateTime>
#include <QLocale>
#include <QTimeZone>

using namespace Qt::StringLiterals;

namespace
{

QVariantMap describeZone(const QString &id)
{
    const QTimeZone zone(id.toLatin1());
    const QString city = id.section(u'/', -1).replace(u'_', u' ');
    QString region = id.section(u'/', 0, -2).replace(u'_', u' ');
    region.replace("/"_L1, ", "_L1);
    const QString offset =
        zone.isValid() ? zone.displayName(QDateTime::currentDateTimeUtc(), QTimeZone::OffsetName) : QString();
    QStringList detail{region, offset};
    detail.removeAll(QString());
    return {{u"value"_s, id}, {u"label"_s, city}, {u"detail"_s, detail.join(u" · "_s)}};
}

} // namespace

TimeSettings::TimeSettings(QObject *parent)
    : TimeSettings(QDBusConnection::systemBus(), parent)
{
}

TimeSettings::TimeSettings(const QDBusConnection &bus, QObject *parent)
    : SystemService(bus, {.name = u"org.freedesktop.timedate1"_s, .path = u"/org/freedesktop/timedate1"_s}, parent)
{
}

void TimeSettings::loadTimeZones()
{
    if (m_loading || !m_timeZones.isEmpty()) {
        return;
    }
    m_loading = true;
    call(u"ListTimezones"_s, {}, [this](const QDBusMessage &reply) {
        m_loading = false;
        if (reply.type() == QDBusMessage::ErrorMessage) {
            Q_EMIT failed(tr("The list of time zones could not be read: %1").arg(reply.errorMessage()));
            return;
        }
        const QStringList ids = reply.arguments().value(0).toStringList();
        for (const QString &id : ids) {
            m_timeZones.append(describeZone(id));
        }
        Q_EMIT timeZonesChanged();
    });
}

void TimeSettings::setTimeZone(const QString &timeZone)
{
    if (timeZone != this->timeZone()) {
        change(u"SetTimezone"_s, {timeZone, true});
    }
}

void TimeSettings::setAutomatic(bool automatic)
{
    change(u"SetNTP"_s, {automatic, true});
}

bool TimeSettings::isValidClock(const QString &date, const QString &time)
{
    return QDate::fromString(date, Qt::ISODate).isValid() && QTime::fromString(time, u"HH:mm"_s).isValid();
}

void TimeSettings::setClock(const QString &date, const QString &time)
{
    if (!isValidClock(date, time)) {
        Q_EMIT failed(tr("That is not a date and time. Write the date as 2026-12-24 and the time as 18:30."));
        return;
    }
    const QDateTime wanted(QDate::fromString(date, Qt::ISODate), QTime::fromString(time, u"HH:mm"_s), now().timeZone());
    // Microseconds since 1970, not relative to the current time.
    change(u"SetTime"_s, {qlonglong(wanted.toMSecsSinceEpoch() * 1000), false, true});
}

QDateTime TimeSettings::now() const
{
    const QTimeZone zone(timeZone().toLatin1());
    return QDateTime::currentDateTimeUtc().toTimeZone(zone.isValid() ? zone : QTimeZone::systemTimeZone());
}

QString TimeSettings::timeText() const
{
    return QLocale().toString(now().time(), QLocale::ShortFormat);
}

QString TimeSettings::dateText() const
{
    return QLocale().toString(now().date(), QLocale::LongFormat);
}

QString TimeSettings::isoDate() const
{
    return now().date().toString(Qt::ISODate);
}

QString TimeSettings::isoTime() const
{
    return now().time().toString(u"HH:mm"_s);
}
