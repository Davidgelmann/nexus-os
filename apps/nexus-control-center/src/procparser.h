#pragma once

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QSet>
#include <QString>

#include <optional>

/// Readers for the text files of /proc. They take the content, so tests can use
/// fixtures. Lines that make no sense are left out.
namespace procparser
{

/// Ticks since the computer started.
struct CpuTimes {
    quint64 total = 0;
    quint64 idle = 0;
};

/// Processor time from /proc/stat. The key is the core's number, -1 is the sum.
QMap<int, CpuTimes> cpuTimes(const QByteArray &stat);

/// Share of time from 0 to 1 that was not idle.
double cpuUsage(const CpuTimes &before, const CpuTimes &after);

struct Memory {
    quint64 total = 0;
    quint64 available = 0;
    quint64 swapTotal = 0;
    quint64 swapFree = 0;
};

/// Bytes from /proc/meminfo.
Memory memory(const QByteArray &meminfo);

/// Bytes in both directions, for a network interface or a disk.
struct Traffic {
    quint64 in = 0;
    quint64 out = 0;
};

/// Received and sent bytes from /proc/net/dev.
QMap<QString, Traffic> networkTraffic(const QByteArray &netDev);

/// Read and written bytes from /proc/diskstats, only for the devices in `disks`.
QMap<QString, Traffic> diskTraffic(const QByteArray &diskstats, const QSet<QString> &disks);

/// Seconds from /proc/uptime, or 0.
double uptime(const QByteArray &content);

struct ProcessStat {
    int pid = 0;
    /// The kernel cuts it after 15 bytes.
    QString name;
    char state = '?';
    bool kernelThread = false;
    /// Processor time used so far.
    quint64 ticks = 0;
    /// Ticks after the computer started. With the PID it names one process.
    quint64 startTime = 0;
};

/// /proc/PID/stat. The name may contain spaces, brackets and line breaks.
std::optional<ProcessStat> processStat(const QByteArray &stat);

struct ProcessStatus {
    /// The real, effective, saved and file system user.
    QList<uint> users;
    quint64 memory = 0;
};

/// /proc/PID/status.
std::optional<ProcessStatus> processStatus(const QByteArray &status);

/// The program's full name, when `commandLine` continues the cut `shortName`.
QString fullName(const QString &shortName, const QByteArray &commandLine);

} // namespace procparser
