#include "foldercleaner.h"

#include <QDir>
#include <QFile>
#include <QLoggingCategory>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <optional>
#include <sys/stat.h>
#include <unistd.h>

Q_LOGGING_CATEGORY(logFolder, "nexus.controlcenter.folder")

namespace
{

constexpr int FolderFlags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK;
// Every level keeps a folder open, and the number of open files is limited.
constexpr int DeepestLevel = 200;

/// Names the mount that an open folder belongs to, or nothing if it is unknown.
/// The device is not enough, because a bind mount has the same one.
std::optional<quint64> mountOf(int descriptor)
{
    struct statx info = {};
    if (statx(descriptor, "", AT_EMPTY_PATH, STATX_MNT_ID, &info) != 0 || (info.stx_mask & STATX_MNT_ID) == 0) {
        return std::nullopt;
    }
    return info.stx_mnt_id;
}

class Walker
{
public:
    Walker(dev_t device, quint64 mount, bool remove)
        : m_device(device)
        , m_mount(mount)
        , m_remove(remove)
    {
    }

    /// Takes over `descriptor`.
    void walk(int descriptor, int level)
    {
        DIR *folder = fdopendir(descriptor);
        if (folder == nullptr) {
            close(descriptor);
            ++m_result.failures;
            return;
        }
        while (const dirent *entry = readdir(folder)) {
            if (std::strcmp(entry->d_name, ".") != 0 && std::strcmp(entry->d_name, "..") != 0) {
                visit(descriptor, entry->d_name, level);
            }
        }
        closedir(folder);
    }

    [[nodiscard]] FolderResult result() const { return m_result; }

private:
    void visit(int parent, const char *name, int level)
    {
        struct stat info = {};
        if (fstatat(parent, name, &info, AT_SYMLINK_NOFOLLOW) != 0) {
            m_result.failures += errno == ENOENT ? 0 : 1;
            return;
        }
        const bool isFolder = S_ISDIR(info.st_mode);
        if (isFolder) {
            const int child = level < DeepestLevel ? openat(parent, name, FolderFlags) : -1;
            struct stat opened = {};
            if (child < 0 || fstat(child, &opened) != 0 || opened.st_dev != m_device || mountOf(child) != m_mount) {
                if (child >= 0) {
                    close(child);
                }
                ++m_result.failures;
                return;
            }
            walk(child, level + 1);
        }
        if (m_remove && unlinkat(parent, name, isFolder ? AT_REMOVEDIR : 0) != 0) {
            // A folder that is not empty was counted where something stayed.
            const bool counted = errno == ENOENT || errno == ENOTEMPTY || errno == EEXIST;
            m_result.failures += counted ? 0 : 1;
            return;
        }
        // Space is freed with the last name of a file.
        if (info.st_nlink <= 1 || isFolder) {
            constexpr quint64 block = 512;
            m_result.bytes += static_cast<quint64>(info.st_blocks) * block;
        }
    }

    dev_t m_device;
    quint64 m_mount;
    bool m_remove;
    FolderResult m_result;
};

FolderResult process(const QString &path, bool remove)
{
    const int descriptor = open(QFile::encodeName(path).constData(), FolderFlags);
    struct stat info = {};
    if (descriptor < 0 || fstat(descriptor, &info) != 0) {
        const int error = errno;
        if (descriptor >= 0) {
            close(descriptor);
        }
        if (error != ENOENT) {
            qCWarning(logFolder, "Folder cannot be opened: %s", std::strerror(error));
        }
        return {.valid = error == ENOENT};
    }
    const std::optional<quint64> mount = mountOf(descriptor);
    if (!mount || info.st_uid != geteuid()) {
        close(descriptor);
        qCWarning(logFolder, "The folder belongs to someone else, or its mount is unknown");
        return {.valid = false};
    }
    Walker walker(info.st_dev, *mount, remove);
    walker.walk(descriptor, 0);
    return walker.result();
}

} // namespace

FolderResult measureFolder(const QString &path)
{
    return process(path, false);
}

FolderResult emptyFolder(const QString &path)
{
    return process(path, true);
}

bool isSafeCache(const QString &cache, const QString &home, const QStringList &precious)
{
    // Links in the parents count too, so both sides are resolved.
    const QString folder = QDir(cache).canonicalPath();
    if (!QDir::isAbsolutePath(cache) || folder.isEmpty() || folder == QDir::rootPath()) {
        return false;
    }
    const auto resolve = [](const QString &path) {
        const QString resolved = QDir(path).canonicalPath();
        return resolved.isEmpty() ? QDir::cleanPath(path) : resolved;
    };
    const auto holds = [](const QString &outer, const QString &inner) {
        return inner == outer || inner.startsWith(outer + u'/');
    };
    const QString homeFolder = resolve(home);
    if (holds(folder, homeFolder)) {
        return false;
    }
    return std::ranges::none_of(precious, [&](const QString &path) {
        const QString kept = resolve(path);
        // Without folders of their own, documents and so on lie in the home
        // folder, where the cache belongs too.
        return holds(folder, kept) || (!holds(kept, homeFolder) && holds(kept, folder));
    });
}
