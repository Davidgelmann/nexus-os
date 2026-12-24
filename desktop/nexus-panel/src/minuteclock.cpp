#include "minuteclock.h"

#include <QDBusConnection>
#include <QLoggingCategory>
#include <QRegularExpression>

#include <cerrno>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <sys/timerfd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcClock, "nexus.panel.clock")

MinuteClock::MinuteClock(QObject *parent)
    : QObject(parent)
    , m_timer(timerfd_create(CLOCK_REALTIME, TFD_NONBLOCK | TFD_CLOEXEC))
{
    if (m_timer < 0) {
        qCWarning(lcClock) << "The clock stands still, no kernel timer:" << std::strerror(errno);
    } else {
        m_notifier = std::make_unique<QSocketNotifier>(m_timer, QSocketNotifier::Read);
        connect(m_notifier.get(), &QSocketNotifier::activated, this, [this] {
            // Fails with ECANCELED when the clock was set, which is as good a
            // reason to update as a new minute.
            std::uint64_t expirations = 0;
            [[maybe_unused]] const ssize_t result = read(m_timer, &expirations, sizeof(expirations));
            arm();
            update();
        });
        arm();
    }
    // systemd tells everybody when the time zone changes.
    QDBusConnection::systemBus().connect(u"org.freedesktop.timedate1"_s, u"/org/freedesktop/timedate1"_s,
                                         u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s, this,
                                         SLOT(updateTimeZone()));
    update();
}

MinuteClock::~MinuteClock()
{
    m_notifier.reset();
    if (m_timer >= 0) {
        close(m_timer);
    }
}

qint64 MinuteClock::nextMinute(qint64 secondsSinceEpoch)
{
    return (secondsSinceEpoch / 60 + 1) * 60;
}

void MinuteClock::arm()
{
    itimerspec next{};
    // Seconds since the epoch have no leap seconds, and all time zones in use
    // differ by whole minutes.
    next.it_value.tv_sec = nextMinute(std::time(nullptr));
    if (timerfd_settime(m_timer, TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET, &next, nullptr) != 0) {
        qCWarning(lcClock) << "Cannot wait for the next minute:" << std::strerror(errno);
    }
}

void MinuteClock::updateTimeZone()
{
    tzset();
    update();
}

void MinuteClock::update()
{
    const QLocale locale = QLocale::system();
    const QDateTime now = QDateTime::currentDateTime();
    m_time = locale.toString(now.time(), timeFormat(locale));
    m_shortDate = locale.toString(now.date(), shortDateFormat(locale));
    m_longDate = locale.toString(now.date(), QLocale::LongFormat);
    const bool newDay = m_day != now.date();
    m_day = now.date();
    Q_EMIT minuteChanged();
    if (newDay) {
        Q_EMIT dayChanged();
    }
}

QString MinuteClock::timeFormat(const QLocale &locale)
{
    static const QRegularExpression seconds(u"[:.]ss?"_s);
    return locale.timeFormat(QLocale::ShortFormat).remove(seconds);
}

QString MinuteClock::shortDateFormat(const QLocale &locale)
{
    // Qt has no format without a year, so take it out of the long one together
    // with the text that belongs to it, such as "de" in Spanish.
    static const QRegularExpression year(u"[\\s,./-]*(?:'[^']*'\\s*)?y+(?:\\s*'[^']*'|年|년|\\s*г\\.)?"_s);
    static const QRegularExpression separators(u"^[\\s,./-]+|[\\s,/-]+$"_s);
    return locale.dateFormat(QLocale::LongFormat)
        .remove(year)
        .replace("dddd"_L1, "ddd"_L1)
        .replace("MMMM"_L1, "MMM"_L1)
        .remove(separators);
}
