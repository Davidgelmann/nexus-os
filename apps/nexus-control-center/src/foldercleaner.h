#pragma once

#include <QString>
#include <QStringList>

/// Size of a folder and what happened to it.
struct FolderResult {
    /// The folder itself could be used. A missing folder counts as empty.
    bool valid = true;
    /// Space of the files that were counted or removed.
    quint64 bytes = 0;
    /// Files and folders that could not be read or removed.
    int failures = 0;
};

/// Both walk through open folders instead of paths and never through a symbolic
/// link or into another mount, not even a bind mount of the same disk. So nothing outside `path` can be reached,
/// even if somebody swaps a folder for a link meanwhile. They can take long.
FolderResult measureFolder(const QString &path);
/// Removes what is in the folder and keeps the folder.
FolderResult emptyFolder(const QString &path);

/// Whether `cache` can only be a cache. It is not if it is or contains `home`
/// or one of the folders in `precious`, or lies in one of the latter, which a wrong XDG_CACHE_HOME could cause.
bool isSafeCache(const QString &cache, const QString &home, const QStringList &precious);
