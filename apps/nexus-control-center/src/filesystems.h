#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

struct FileSystem {
    QString device;
    QString mountPoint;
    QString type;
    /// Bytes. `available` is what the user can still write.
    quint64 total = 0;
    quint64 available = 0;
    bool readOnly = false;
};

/// File systems on local disks from /proc/self/mountinfo, each one once. Bind
/// mounts, snaps, disk images and virtual or network file systems are left out.
QList<FileSystem> parseMounts(const QByteArray &mountinfo);

/// The same for this computer, with sizes. Can wait for a disk to wake up.
QList<FileSystem> readFileSystems();
