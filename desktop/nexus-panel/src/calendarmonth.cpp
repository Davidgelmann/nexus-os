#include "calendarmonth.h"

#include <QRegularExpression>

using namespace Qt::StringLiterals;

CalendarMonth::CalendarMonth(QObject *parent)
    : CalendarMonth(QLocale::system(), QDate::currentDate(), parent)
{
}

CalendarMonth::CalendarMonth(const QLocale &locale, QDate today, QObject *parent)
    : QAbstractListModel(parent)
    , m_locale(locale)
    , m_today(today)
    , m_selected(today)
{
}

int CalendarMonth::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : Cells;
}

QVariant CalendarMonth::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const QDate date = firstCell().addDays(index.row());
    switch (role) {
    case DayRole:
        return m_locale.toString(date.day());
    case InMonthRole:
        return date.month() == m_selected.month();
    case TodayRole:
        return date == m_today;
    case SelectedRole:
        return date == m_selected;
    case Qt::DisplayRole:
    case NameRole:
        return m_locale.toString(date, QLocale::LongFormat);
    default:
        return {};
    }
}

QHash<int, QByteArray> CalendarMonth::roleNames() const
{
    return {{DayRole, "day"},
            {InMonthRole, "inMonth"},
            {TodayRole, "today"},
            {SelectedRole, "selected"},
            {NameRole, "name"}};
}

QDate CalendarMonth::firstCell() const
{
    const QDate first(m_selected.year(), m_selected.month(), 1);
    const int before = (first.dayOfWeek() - int(m_locale.firstDayOfWeek()) + Columns) % Columns;
    return first.addDays(-before);
}

QString CalendarMonth::title() const
{
    return m_locale.standaloneMonthName(m_selected.month()) + u' ' + QString::number(m_selected.year());
}

QString CalendarMonth::selectedWeekday() const
{
    return m_locale.standaloneDayName(m_selected.dayOfWeek());
}

QString CalendarMonth::selectedDate() const
{
    static const QRegularExpression weekday(u"[\\s,]*dddd[\\s,.]*"_s);
    return m_locale.toString(m_selected, m_locale.dateFormat(QLocale::LongFormat).remove(weekday));
}

QString CalendarMonth::selectedName() const
{
    return m_locale.toString(m_selected, QLocale::LongFormat);
}

QStringList CalendarMonth::weekdays() const
{
    QStringList names;
    for (int column = 0; column < Columns; ++column) {
        const int day = ((int(m_locale.firstDayOfWeek()) - 1 + column) % Columns) + 1;
        names.append(m_locale.standaloneDayName(day, QLocale::ShortFormat));
    }
    return names;
}

void CalendarMonth::moveDays(int days)
{
    setSelected(m_selected.addDays(days));
}

void CalendarMonth::moveMonths(int months)
{
    setSelected(m_selected.addMonths(months));
}

void CalendarMonth::select(int index)
{
    if (index >= 0 && index < Cells) {
        setSelected(firstCell().addDays(index));
    }
}

void CalendarMonth::goToToday()
{
    updateToday();
    setSelected(m_today);
}

void CalendarMonth::updateToday()
{
    const QDate today = QDate::currentDate();
    if (today == m_today) {
        return;
    }
    const bool follow = m_selected == m_today;
    m_today = today;
    if (follow) {
        setSelected(today);
    } else {
        Q_EMIT dataChanged(index(0), index(Cells - 1), {TodayRole});
        Q_EMIT selectionChanged();
    }
}

void CalendarMonth::setSelected(QDate date)
{
    if (!date.isValid() || date == m_selected) {
        return;
    }
    const QDate old = m_selected;
    m_selected = date;
    // The cells stay and only their content changes, so QML can animate it.
    Q_EMIT dataChanged(index(0), index(Cells - 1));
    Q_EMIT selectionChanged();
    if (old.month() != date.month() || old.year() != date.year()) {
        Q_EMIT monthChanged(date > old ? 1 : -1);
    }
}
