#include "aptlog.h"

#include <KCompressionDevice>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>

#include <algorithm>
#include <memory>
#include <utility>

using namespace Qt::StringLiterals;

namespace
{

Q_LOGGING_CATEGORY(log, "nexus.updatecenter.history")

/// The line of a release upgrade names thousands of packages. Anything longer
/// than this is not a log of APT.
constexpr qint64 MaximumLine = 4LL * 1024 * 1024;
constexpr qint64 MaximumFile = 128LL * 1024 * 1024;
constexpr qsizetype MaximumEntries = 10000;

QDateTime parseTime(const QString &text)
{
    return QDateTime::fromString(text.simplified(), u"yyyy-MM-dd HH:mm:ss"_s);
}

} // namespace

AptLogParser::AptLogParser(Handler handler)
    : m_handler(std::move(handler))
{
}

QList<PackageChange> AptLogParser::parsePackages(PackageChange::Action action, const QString &text)
{
    // name:arch (version, automatic), name:arch (old, new), ...
    QList<PackageChange> changes;
    qsizetype position = 0;
    while (position < text.size()) {
        const qsizetype comma = text.indexOf(u',', position);
        const qsizetype open = text.indexOf(u'(', position);
        const bool hasVersions = open >= 0 && (comma < 0 || open < comma);
        const qsizetype nameEnd = hasVersions ? open : comma < 0 ? text.size() : comma;

        PackageChange change;
        change.action = action;
        change.name = text.sliced(position, nameEnd - position).trimmed().section(u':', 0, 0);
        position = nameEnd + 1;
        if (hasVersions) {
            const qsizetype close = text.indexOf(u')', open);
            const qsizetype end = close < 0 ? text.size() : close;
            QStringList versions = text.sliced(open + 1, end - open - 1).split(u',', Qt::SkipEmptyParts);
            for (QString &version : versions) {
                version = version.trimmed();
            }
            versions.removeAll(u"automatic"_s);
            const bool changesVersion = action == PackageChange::Updated || action == PackageChange::Downgraded;
            if (action == PackageChange::Removed || (changesVersion && versions.size() > 1)) {
                change.oldVersion = versions.value(0);
                change.newVersion = action == PackageChange::Removed ? QString() : versions.value(1);
            } else {
                change.newVersion = versions.value(0);
            }
            const qsizetype next = text.indexOf(u',', end);
            position = next < 0 ? text.size() : next + 1;
        }
        if (!change.name.isEmpty()) {
            changes.append(change);
        }
    }
    return changes;
}

void AptLogParser::addLine(const QByteArray &line)
{
    const qsizetype colon = line.indexOf(": ");
    if (colon <= 0) {
        // Entries are separated by empty lines.
        if (line.trimmed().isEmpty()) {
            finish();
        }
        return;
    }
    const QByteArray key = line.first(colon);
    const QString value = QString::fromUtf8(line.sliced(colon + 2)).trimmed();

    if (key == "Start-Date") {
        finish();
        m_open = true;
        m_entry.start = parseTime(value);
        return;
    }
    if (!m_open) {
        return;
    }
    static const QHash<QByteArray, PackageChange::Action> actions{
        {"Install", PackageChange::Installed},    {"Upgrade", PackageChange::Updated},
        {"Downgrade", PackageChange::Downgraded}, {"Reinstall", PackageChange::Reinstalled},
        {"Remove", PackageChange::Removed},       {"Purge", PackageChange::Removed},
    };
    if (const auto action = actions.constFind(key); action != actions.cend()) {
        m_entry.changes += parsePackages(*action, value);
    } else if (key == "Commandline") {
        m_entry.command = value;
    } else if (key == "Error") {
        m_entry.error = value;
    } else if (key == "End-Date") {
        m_entry.completed = true;
    }
}

void AptLogParser::finish()
{
    if (!m_open) {
        return;
    }
    m_open = false;
    HistoryEntry entry = std::exchange(m_entry, {});
    if (!entry.start.isValid()) {
        qCWarning(log) << "Skipped a run without a valid date";
        return;
    }
    // Runs that changed nothing would only fill the list.
    if (!entry.changes.isEmpty() || !entry.error.isEmpty()) {
        m_handler(std::move(entry));
    }
}

void AptLogParser::read(QIODevice &device, const std::function<bool()> &cancelled)
{
    qint64 total = 0;
    while (total < MaximumFile && !(cancelled && cancelled())) {
        const QByteArray line = device.readLine(MaximumLine);
        if (line.isEmpty()) {
            break;
        }
        total += line.size();
        addLine(line);
    }
    finish();
}

HistoryResult readAptHistory(const QString &directory, const std::function<bool()> &cancelled)
{
    HistoryResult result;
    const QDir folder(directory);
    result.folderExists = folder.exists();
    AptLogParser parser([&](HistoryEntry entry) { result.entries.append(std::move(entry)); });

    const QFileInfoList files =
        folder.entryInfoList({u"history.log"_s, u"history.log.*"_s}, QDir::Files | QDir::System, QDir::Name);
    for (const QFileInfo &file : files) {
        if (cancelled && cancelled()) {
            break;
        }
        // Not a pipe or device, which could block for ever.
        if (!file.isFile()) {
            continue;
        }
        const QString path = file.absoluteFilePath();
        std::unique_ptr<QIODevice> device;
        if (file.suffix() == "gz"_L1) {
            device = std::make_unique<KCompressionDevice>(path, KCompressionDevice::GZip);
        } else {
            device = std::make_unique<QFile>(path);
        }
        if (!device->open(QIODevice::ReadOnly)) {
            qCWarning(log) << "Could not read" << path << device->errorString();
            result.unreadable.append(file.fileName());
            continue;
        }
        parser.read(*device, cancelled);
    }

    // Runs with the same start keep the order of the log, reversed.
    std::ranges::reverse(result.entries);
    std::ranges::stable_sort(result.entries, std::ranges::greater{}, &HistoryEntry::start);
    if (result.entries.size() > MaximumEntries) {
        result.entries.resize(MaximumEntries);
    }
    return result;
}
