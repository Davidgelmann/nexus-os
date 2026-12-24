#pragma once

#include <QAbstractListModel>
#include <QDate>
#include <QLocale>
#include <QQmlEngine>
#include <QStringList>

/// Six weeks of days around one month, with one selected day. The first column
/// is the first day of the week in the user's region.
class CalendarMonth : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    /// For example "December 2026".
    Q_PROPERTY(QString title READ title NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedWeekday READ selectedWeekday NOTIFY selectionChanged)
    /// Day, month and year of the selected day, written out.
    Q_PROPERTY(QString selectedDate READ selectedDate NOTIFY selectionChanged)
    /// The same with the weekday, for assistive technology.
    Q_PROPERTY(QString selectedName READ selectedName NOTIFY selectionChanged)
    Q_PROPERTY(int selectedIndex READ selectedIndex NOTIFY selectionChanged)
    Q_PROPERTY(bool todaySelected READ todaySelected NOTIFY selectionChanged)
    Q_PROPERTY(QStringList weekdays READ weekdays CONSTANT)

public:
    static constexpr int Columns = 7;
    static constexpr int Cells = 6 * Columns;

    enum Role {
        DayRole = Qt::UserRole + 1,
        InMonthRole,
        TodayRole,
        SelectedRole,
        NameRole
    };

    explicit CalendarMonth(QObject *parent = nullptr);
    CalendarMonth(const QLocale &locale, QDate today, QObject *parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] QString title() const;
    [[nodiscard]] QString selectedWeekday() const;
    [[nodiscard]] QString selectedDate() const;
    [[nodiscard]] QString selectedName() const;
    [[nodiscard]] int selectedIndex() const { return int(firstCell().daysTo(m_selected)); }
    [[nodiscard]] bool todaySelected() const { return m_selected == m_today; }
    [[nodiscard]] QStringList weekdays() const;

    [[nodiscard]] QDate selected() const { return m_selected; }
    /// The day in the first cell.
    [[nodiscard]] QDate firstCell() const;

    Q_INVOKABLE void moveDays(int days);
    Q_INVOKABLE void moveMonths(int months);
    Q_INVOKABLE void select(int index);
    /// Reads the current day again and selects it.
    Q_INVOKABLE void goToToday();
    /// Reads the current day again. The selection follows if it was today.
    Q_INVOKABLE void updateToday();

Q_SIGNALS:
    void selectionChanged();
    /// The displayed month changed, forward or back.
    void monthChanged(int direction);

private:
    void setSelected(QDate date);

    QLocale m_locale;
    QDate m_today;
    QDate m_selected;
};
