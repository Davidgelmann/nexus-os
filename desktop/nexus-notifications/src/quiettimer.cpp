#include "quiettimer.h"

#include <QSettings>

#include <algorithm>
#include <chrono>
#include <utility>

using namespace Qt::StringLiterals;

namespace
{

constexpr auto EndKey = "doNotDisturb/until"_L1;
constexpr auto ModeKey = "doNotDisturb/mode"_L1;

} // namespace

QuietTimer::QuietTimer(QString file, QObject *parent)
    : QObject(parent)
    , m_file(std::move(file))
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, [this] { check(); });

    const QSettings settings(m_file, QSettings::IniFormat);
    const QDateTime end = QDateTime::fromString(settings.value(EndKey).toString(), Qt::ISODate);
    const int mode = settings.value(ModeKey).toInt();
    if (end.isValid() && (mode == ForOneHour || mode == UntilMorning)) {
        m_mode = Mode(mode);
        m_end = end;
        // Later, so the owner can connect to ended() first.
        m_timer.start(0);
    }
}

QDateTime QuietTimer::nextMorning(const QDateTime &now)
{
    const QTime morning(7, 0);
    const QDate day = now.time() < morning ? now.date() : now.date().addDays(1);
    return QDateTime(day, morning);
}

void QuietTimer::start(Mode mode, const QDateTime &now)
{
    m_mode = mode;
    switch (mode) {
    case ForOneHour:
        m_end = now.addSecs(3600);
        break;
    case UntilMorning:
        m_end = nextMorning(now);
        break;
    case UntilTurnedOff:
        m_end = {};
        break;
    }
    store();
    schedule(now);
    Q_EMIT changed();
}

void QuietTimer::clear()
{
    if (m_end.isValid() || m_mode != UntilTurnedOff) {
        start(UntilTurnedOff);
    }
}

void QuietTimer::check(const QDateTime &now)
{
    if (m_end.isValid() && now >= m_end) {
        clear();
        Q_EMIT ended();
        return;
    }
    schedule(now);
}

void QuietTimer::schedule(const QDateTime &now)
{
    using namespace std::chrono;
    m_timer.stop();
    if (m_end.isValid()) {
        // Timers stand still while the computer sleeps, so never wait for long.
        m_timer.start(std::clamp(milliseconds(now.msecsTo(m_end)), milliseconds(1), milliseconds(1min)));
    }
}

void QuietTimer::store()
{
    QSettings settings(m_file, QSettings::IniFormat);
    if (m_end.isValid()) {
        settings.setValue(EndKey, m_end.toUTC().toString(Qt::ISODate));
        settings.setValue(ModeKey, int(m_mode));
    } else {
        settings.remove(EndKey);
        settings.remove(ModeKey);
    }
}
