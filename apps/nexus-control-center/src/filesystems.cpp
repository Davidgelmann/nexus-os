#include "filesystems.h"

#include "systemsample.h"

#include <QFile>
#include <QHash>

#include <algorithm>
#include <sys/statvfs.h>

using namespace Qt::StringLiterals;

namespace
{

/// mountinfo writes space, tab, line break and backslash as \040 and so on.
QString unescape(const QByteArray &text)
{
    QByteArray result;
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text[i] == '\\' && i + 3 < text.size()) {
            bool valid = false;
            const uint code = text.sliced(i + 1, 3).toUInt(&valid, 8);
            if (valid && code < 256) {
                result.append(static_cast<char>(code));
                i += 3;
                continue;
            }
        }
        result.append(text[i]);
    }
    return QFile::decodeName(result);
}

bool isReal(const FileSystem &fileSystem)
{
    // A live session and a container run on an overlay.
    if (fileSystem.type == "overlay"_L1) {
        return fileSystem.mountPoint == "/"_L1;
    }
    if (fileSystem.type == "zfs"_L1) {
        return true;
    }
    return fileSystem.device.startsWith("/dev/"_L1) && !fileSystem.device.startsWith("/dev/loop"_L1) &&
           fileSystem.type != "squashfs"_L1 && fileSystem.type != "iso9660"_L1 &&
           !fileSystem.mountPoint.startsWith("/snap/"_L1) && !fileSystem.mountPoint.startsWith("/var/snap/"_L1);
}

/// The mount that stands for a device mounted in several places.
bool isBetter(const FileSystem &candidate, const FileSystem &known)
{
    return candidate.mountPoint.size() < known.mountPoint.size();
}

} // namespace

QList<FileSystem> parseMounts(const QByteArray &mountinfo)
{
    QList<FileSystem> result;
    QHash<QString, qsizetype> places;
    for (const QByteArray &line : mountinfo.split('\n')) {
        // ID, parent, device number, root, mount point, options, optional
        // fields, "-", type, source, options
        const QList<QByteArray> parts = line.split(' ');
        const qsizetype separator = parts.indexOf("-");
        if (separator < 6 || parts.size() < separator + 3) {
            continue;
        }
        const FileSystem fileSystem{.device = unescape(parts[separator + 2]),
                                    .mountPoint = unescape(parts[4]),
                                    .type = QString::fromUtf8(parts[separator + 1]),
                                    .readOnly = parts[5].split(',').contains("ro")};
        // Another root is a bind mount of a folder, but a subvolume on Btrfs.
        const bool bindMount = parts[3] != "/" && fileSystem.type != "btrfs"_L1;
        if (bindMount || !isReal(fileSystem)) {
            continue;
        }
        const auto known = places.constFind(fileSystem.device);
        if (known == places.cend()) {
            places.insert(fileSystem.device, result.size());
            result.append(fileSystem);
        } else if (isBetter(fileSystem, result[*known])) {
            result[*known] = fileSystem;
        }
    }
    std::ranges::sort(result, {}, &FileSystem::mountPoint);
    return result;
}

QList<FileSystem> readFileSystems()
{
    QList<FileSystem> result = parseMounts(readFile(u"/proc/self/mountinfo"_s));
    for (FileSystem &fileSystem : result) {
        struct statvfs info = {};
        if (statvfs(QFile::encodeName(fileSystem.mountPoint).constData(), &info) == 0) {
            // Space reserved for the system counts as used, as in df.
            const quint64 reserved = info.f_bfree - info.f_bavail;
            fileSystem.total = (info.f_blocks - reserved) * info.f_frsize;
            fileSystem.available = info.f_bavail * info.f_frsize;
        }
    }
    result.removeIf([](const FileSystem &fileSystem) { return fileSystem.total == 0; });
    return result;
}
