#include "systemreaders.h"

#include <QFile>
#include <QLoggingCategory>

#include <limits>

Q_LOGGING_CATEGORY(lcSystemReaders, "nexus.shell.system")

namespace nexus
{

namespace
{

constexpr qint64 bytesPerKibibyte = 1024;
constexpr qint64 maximumFileSize = 64 * bytesPerKibibyte;

bool isValidKey(const QByteArray &key)
{
    if (key.isEmpty() || (key.front() >= '0' && key.front() <= '9')) {
        return false;
    }
    for (const char c : key) {
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) {
            return false;
        }
    }
    return true;
}

/// Undoes the shell quoting that os-release(5) allows. Returns nullopt when a
/// quote is not closed.
std::optional<QByteArray> unquote(const QByteArray &raw)
{
    if (raw.isEmpty() || (raw.front() != '"' && raw.front() != '\'')) {
        return raw;
    }
    const char quote = raw.front();
    if (raw.size() < 2 || raw.back() != quote) {
        return std::nullopt;
    }
    QByteArray inner = raw.sliced(1, raw.size() - 2);
    if (quote == '\'') {
        return inner;
    }

    QByteArray result;
    result.reserve(inner.size());
    for (qsizetype i = 0; i < inner.size(); ++i) {
        if (inner.at(i) == '\\') {
            if (++i == inner.size()) {
                return std::nullopt;
            }
        }
        result.append(inner.at(i));
    }
    return result;
}

} // namespace

OsRelease parseOsRelease(const QByteArray &contents)
{
    OsRelease result;
    const QList<QByteArray> lines = contents.split('\n');
    for (const QByteArray &rawLine : lines) {
        const QByteArray line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith('#')) {
            continue;
        }
        const qsizetype separator = line.indexOf('=');
        if (separator <= 0) {
            continue;
        }
        const QByteArray key = line.first(separator);
        const std::optional<QByteArray> value = unquote(line.sliced(separator + 1));
        if (!isValidKey(key) || !value) {
            continue;
        }
        result.insert(QString::fromLatin1(key), QString::fromUtf8(*value));
    }
    return result;
}

std::optional<qint64> parseMemTotalBytes(const QByteArray &contents)
{
    const QList<QByteArray> lines = contents.split('\n');
    for (const QByteArray &line : lines) {
        if (!line.startsWith("MemTotal:")) {
            continue;
        }
        const QList<QByteArray> fields = line.simplified().split(' ');
        if (fields.size() != 3 || fields.at(2) != "kB") {
            return std::nullopt;
        }
        bool ok = false;
        const qint64 kibibytes = fields.at(1).toLongLong(&ok);
        if (!ok || kibibytes <= 0 || kibibytes > std::numeric_limits<qint64>::max() / bytesPerKibibyte) {
            return std::nullopt;
        }
        return kibibytes * bytesPerKibibyte;
    }
    return std::nullopt;
}

std::optional<QByteArray> readSystemFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        qCWarning(lcSystemReaders) << "Cannot read" << path << ":" << file.errorString();
        return std::nullopt;
    }
    return file.read(maximumFileSize);
}

} // namespace nexus
