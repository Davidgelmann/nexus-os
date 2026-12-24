#pragma once

#include <QDateTime>
#include <QHash>
#include <QString>

/// Counts how often applications are started, so that the launcher can show
/// the ones in use first. The file stays on this computer and only its owner
/// can read it. A start loses half of its weight every two weeks.
class UsageStore
{
public:
    explicit UsageStore(const QString &path);

    /// `$XDG_STATE_HOME/nexus-os/launcher-usage.json`
    [[nodiscard]] static QString defaultPath();

    void record(const QString &app, const QDateTime &now = QDateTime::currentDateTimeUtc());
    void clear();

    [[nodiscard]] bool isEmpty() const { return m_items.isEmpty(); }
    /// 0 for an application that was never started from here.
    [[nodiscard]] double score(const QString &app, const QDateTime &now = QDateTime::currentDateTimeUtc()) const;

private:
    struct Item {
        double score = 0;
        QDateTime last;
    };

    static double decayed(const Item &item, const QDateTime &now);
    void read();
    void write() const;

    QString m_path;
    QHash<QString, Item> m_items;
};
