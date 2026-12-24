#pragma once

#include <QDateTime>
#include <QLocale>
#include <QObject>
#include <QQmlEngine>
#include <QSocketNotifier>
#include <QString>

#include <memory>

/// The time of day in whole minutes.
///
/// A kernel timer fires at the start of each minute of the real clock, and
/// also when somebody sets the clock or the computer wakes up. So the display
/// is never late and the process sleeps in between.
class MinuteClock : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    /// In the format of the user's region, without seconds.
    Q_PROPERTY(QString time READ time NOTIFY minuteChanged)
    /// Weekday, day and month, shortened, in the order of the user's region.
    Q_PROPERTY(QString shortDate READ shortDate NOTIFY minuteChanged)
    Q_PROPERTY(QString longDate READ longDate NOTIFY minuteChanged)

public:
    explicit MinuteClock(QObject *parent = nullptr);
    ~MinuteClock() override;

    [[nodiscard]] QString time() const { return m_time; }
    [[nodiscard]] QString shortDate() const { return m_shortDate; }
    [[nodiscard]] QString longDate() const { return m_longDate; }

    /// Seconds since the epoch at which the next minute starts.
    static qint64 nextMinute(qint64 secondsSinceEpoch);
    static QString timeFormat(const QLocale &locale);
    static QString shortDateFormat(const QLocale &locale);

Q_SIGNALS:
    void minuteChanged();
    void dayChanged();

private Q_SLOTS:
    void updateTimeZone();

private:
    void arm();
    void update();

    int m_timer = -1;
    std::unique_ptr<QSocketNotifier> m_notifier;
    QDate m_day;
    QString m_time;
    QString m_shortDate;
    QString m_longDate;
};
