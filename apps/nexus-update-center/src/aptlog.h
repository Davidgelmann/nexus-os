#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

class QIODevice;

struct PackageChange {
    enum Action {
        Installed,
        Updated,
        Downgraded,
        Reinstalled,
        Removed,
    };

    Action action = Installed;
    /// Without the architecture.
    QString name;
    /// Empty if the log does not say.
    QString oldVersion;
    QString newVersion;

    bool operator==(const PackageChange &) const = default;
};

/// One run of APT.
struct HistoryEntry {
    QDateTime start;
    QString command;
    QString error;
    /// The log has an end for it. Without one it was interrupted or still runs.
    bool completed = false;
    QList<PackageChange> changes;
};

/// Reads the format of /var/log/apt/history.log line by line. Unknown and
/// broken lines are skipped.
class AptLogParser
{
public:
    using Handler = std::function<void(HistoryEntry)>;

    explicit AptLogParser(Handler handler);
    void addLine(const QByteArray &line);
    /// Call it after the last line.
    void finish();

    /// Feeds a device to the end, or until `cancelled` returns true.
    void read(QIODevice &device, const std::function<bool()> &cancelled = {});

    [[nodiscard]] static QList<PackageChange> parsePackages(PackageChange::Action action, const QString &text);

private:
    Handler m_handler;
    HistoryEntry m_entry;
    bool m_open = false;
};

struct HistoryResult {
    /// Newest first.
    QList<HistoryEntry> entries;
    /// Files that exist but could not be read.
    QStringList unreadable;
    bool folderExists = false;
};

/// Reads history.log and its rotated files in `directory`. Blocks, so run it in
/// a worker thread.
[[nodiscard]] HistoryResult readAptHistory(const QString &directory, const std::function<bool()> &cancelled = {});
