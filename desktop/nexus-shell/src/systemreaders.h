#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QtTypes>

#include <optional>

/// Parsers for documented Linux system files. They take file contents, not
/// paths, so tests can cover malformed input.
namespace nexus
{

using OsRelease = QHash<QString, QString>;

/// Parses os-release(5) data. Malformed lines are skipped.
[[nodiscard]] OsRelease parseOsRelease(const QByteArray &contents);

/// Returns MemTotal from /proc/meminfo data in bytes, or nullopt when the
/// field is missing or malformed.
[[nodiscard]] std::optional<qint64> parseMemTotalBytes(const QByteArray &contents);

/// Reads a small system file. Logs a warning and returns nullopt on failure.
[[nodiscard]] std::optional<QByteArray> readSystemFile(const QString &path);

} // namespace nexus
