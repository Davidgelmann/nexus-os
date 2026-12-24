#pragma once

#include <QList>
#include <QString>
#include <QUrl>

/// Helpers for names and paths that come from the disk, the clipboard or the
/// keyboard, so they can hold any character except '/' and NUL.
namespace filenames
{

/// The name as one line of text. Line breaks, other control characters and
/// characters that turn the reading direction become visible symbols, so a name
/// cannot pretend to have another ending. Only for display.
[[nodiscard]] QString forDisplay(const QString &name);

/// Address of `name` in `folder`. Does not interpret '%', '?' or '#'.
[[nodiscard]] QUrl childUrl(const QUrl &folder, const QString &name);
[[nodiscard]] QUrl parentUrl(const QUrl &url);
/// Without a slash at the end, so a link to a folder means the link itself.
[[nodiscard]] QUrl cleaned(const QUrl &url);

[[nodiscard]] bool isTrash(const QUrl &url);
/// Files on this computer and the trash. Other addresses are not supported.
[[nodiscard]] bool isSupported(const QUrl &url);

/// Cleaned addresses without duplicates, for an operation on whole items. Empty
/// if one of them is not supported or is the root of the disk or the trash.
[[nodiscard]] QList<QUrl> itemsToChange(const QList<QUrl> &urls);

/// Something has this path, even if it is a link that leads nowhere.
[[nodiscard]] bool existsAt(const QString &path);
/// Both paths lead to the same file, for example through a hard link.
[[nodiscard]] bool sameFile(const QString &first, const QString &second);
/// `folder` is `source` or lies inside it, also when reached through a link.
[[nodiscard]] bool isInside(const QUrl &folder, const QUrl &source);

/// Why `name` cannot be given to a file in `folder`, or empty. `current` is the
/// name it has now, or empty for a new file.
[[nodiscard]] QString problemWithName(const QUrl &folder, const QString &name, const QString &current);

/// Name for a second file like `name` that does not exist in `folder` yet.
[[nodiscard]] QString freeName(const QUrl &folder, const QString &name);

[[nodiscard]] QString sizeText(quint64 bytes);
/// "1 item" or "12 items".
[[nodiscard]] QString itemsText(int count);

} // namespace filenames
