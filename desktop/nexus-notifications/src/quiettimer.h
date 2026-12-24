#pragma once

#include <QDateTime>
#include <QObject>
#include <QTimer>

/// Remembers when do not disturb ends by itself. It survives a restart, and
/// follows the wall clock, so time that the computer sleeps counts too.
class QuietTimer : public QObject
{
    Q_OBJECT

public:
    enum Mode {
        UntilTurnedOff,
        ForOneHour,
        UntilMorning
    };
    Q_ENUM(Mode)

    /// `file` stores the end.
    explicit QuietTimer(QString file, QObject *parent = nullptr);

    [[nodiscard]] Mode mode() const { return m_mode; }
    /// Not valid without an end.
    [[nodiscard]] QDateTime end() const { return m_end; }

    void start(Mode mode, const QDateTime &now = QDateTime::currentDateTime());
    /// Forgets the end.
    void clear();
    /// Emits ended() if the end has passed at `now`.
    void check(const QDateTime &now = QDateTime::currentDateTime());

    /// The next time it is 7 in the morning.
    [[nodiscard]] static QDateTime nextMorning(const QDateTime &now);

Q_SIGNALS:
    void changed();
    void ended();

private:
    void store();
    void schedule(const QDateTime &now);

    QString m_file;
    Mode m_mode = UntilTurnedOff;
    QDateTime m_end;
    QTimer m_timer;
};
