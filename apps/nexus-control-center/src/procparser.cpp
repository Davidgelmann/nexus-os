#include "procparser.h"

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{

QList<QByteArray> lines(const QByteArray &content)
{
    return content.split('\n');
}

QList<QByteArray> fields(const QByteArray &line)
{
    return line.simplified().split(' ');
}

/// Value of a "Name:   123 kB" line in bytes.
quint64 kilobytes(const QByteArray &value)
{
    constexpr quint64 kilobyte = 1024;
    return fields(value).constFirst().toULongLong() * kilobyte;
}

} // namespace

QMap<int, procparser::CpuTimes> procparser::cpuTimes(const QByteArray &stat)
{
    QMap<int, CpuTimes> result;
    for (const QByteArray &line : lines(stat)) {
        const QList<QByteArray> parts = fields(line);
        if (!parts.constFirst().startsWith("cpu") || parts.size() < 5) {
            continue;
        }
        int core = -1;
        if (parts.constFirst() != "cpu") {
            bool isNumber = false;
            core = parts.constFirst().sliced(3).toInt(&isNumber);
            if (!isNumber || core < 0) {
                continue;
            }
        }
        // user nice system idle iowait irq softirq steal. Guest time follows
        // and is already part of user.
        CpuTimes times;
        const qsizetype end = std::min<qsizetype>(parts.size(), 9);
        for (qsizetype i = 1; i < end; ++i) {
            const quint64 ticks = parts[i].toULongLong();
            times.total += ticks;
            if (i == 4 || i == 5) {
                times.idle += ticks;
            }
        }
        result.insert(core, times);
    }
    return result;
}

double procparser::cpuUsage(const CpuTimes &before, const CpuTimes &after)
{
    if (after.total <= before.total) {
        return 0;
    }
    const auto total = static_cast<double>(after.total - before.total);
    // The kernel may correct idle time downwards.
    const auto idle = after.idle > before.idle ? static_cast<double>(after.idle - before.idle) : 0.0;
    return std::clamp(1 - idle / total, 0.0, 1.0);
}

procparser::Memory procparser::memory(const QByteArray &meminfo)
{
    Memory result;
    for (const QByteArray &line : lines(meminfo)) {
        const qsizetype colon = line.indexOf(':');
        if (colon < 0) {
            continue;
        }
        const QByteArray name = line.first(colon);
        const quint64 value = kilobytes(line.sliced(colon + 1));
        if (name == "MemTotal") {
            result.total = value;
        } else if (name == "MemAvailable") {
            result.available = value;
        } else if (name == "SwapTotal") {
            result.swapTotal = value;
        } else if (name == "SwapFree") {
            result.swapFree = value;
        }
    }
    result.available = std::min(result.available, result.total);
    result.swapFree = std::min(result.swapFree, result.swapTotal);
    return result;
}

QMap<QString, procparser::Traffic> procparser::networkTraffic(const QByteArray &netDev)
{
    QMap<QString, Traffic> result;
    for (const QByteArray &line : lines(netDev)) {
        // Large numbers can follow the colon without a space.
        const qsizetype colon = line.lastIndexOf(':');
        if (colon < 0) {
            continue;
        }
        const QList<QByteArray> parts = fields(line.sliced(colon + 1));
        if (parts.size() >= 9) {
            result.insert(QString::fromUtf8(line.first(colon).trimmed()),
                          {.in = parts[0].toULongLong(), .out = parts[8].toULongLong()});
        }
    }
    return result;
}

QMap<QString, procparser::Traffic> procparser::diskTraffic(const QByteArray &diskstats, const QSet<QString> &disks)
{
    // Always 512 here, whatever the disk uses itself.
    constexpr quint64 sector = 512;
    QMap<QString, Traffic> result;
    for (const QByteArray &line : lines(diskstats)) {
        const QList<QByteArray> parts = fields(line);
        if (parts.size() < 10) {
            continue;
        }
        const QString name = QString::fromUtf8(parts[2]);
        if (disks.contains(name)) {
            result.insert(name, {.in = parts[5].toULongLong() * sector, .out = parts[9].toULongLong() * sector});
        }
    }
    return result;
}

double procparser::uptime(const QByteArray &content)
{
    return std::max(0.0, fields(content).constFirst().toDouble());
}

std::optional<procparser::ProcessStat> procparser::processStat(const QByteArray &stat)
{
    // Only the last bracket ends the name, because the name can contain some.
    const qsizetype open = stat.indexOf('(');
    const qsizetype close = stat.lastIndexOf(')');
    if (open < 1 || close < open) {
        return std::nullopt;
    }
    const QList<QByteArray> rest = fields(stat.sliced(close + 1));
    // Field numbers in proc_pid_stat(5) start at 1, and `rest` at field 3.
    constexpr int offset = 3;
    constexpr int stateField = 3;
    constexpr int flagsField = 9;
    constexpr int userTimeField = 14;
    constexpr int systemTimeField = 15;
    constexpr int startTimeField = 22;
    if (rest.size() <= startTimeField - offset || rest[stateField - offset].size() != 1) {
        return std::nullopt;
    }
    ProcessStat result;
    bool pidValid = false;
    bool startValid = false;
    result.pid = stat.first(open).trimmed().toInt(&pidValid);
    result.startTime = rest[startTimeField - offset].toULongLong(&startValid);
    if (!pidValid || result.pid <= 0 || !startValid) {
        return std::nullopt;
    }
    constexpr uint kernelThreadFlag = 0x00200000;
    result.name = QString::fromUtf8(stat.sliced(open + 1, close - open - 1)).simplified();
    result.state = rest[stateField - offset].at(0);
    result.kernelThread = (rest[flagsField - offset].toUInt() & kernelThreadFlag) != 0;
    result.ticks = rest[userTimeField - offset].toULongLong() + rest[systemTimeField - offset].toULongLong();
    return result;
}

std::optional<procparser::ProcessStatus> procparser::processStatus(const QByteArray &status)
{
    ProcessStatus result;
    for (const QByteArray &line : lines(status)) {
        if (line.startsWith("Uid:")) {
            for (const QByteArray &part : fields(line.sliced(4))) {
                bool valid = false;
                const uint user = part.toUInt(&valid);
                if (valid) {
                    result.users.append(user);
                }
            }
        } else if (line.startsWith("VmRSS:")) {
            result.memory = kilobytes(line.sliced(6));
        }
    }
    return result.users.size() == 4 ? std::optional(result) : std::nullopt;
}

QString procparser::fullName(const QString &shortName, const QByteArray &commandLine)
{
    constexpr qsizetype kernelLimit = 15;
    if (shortName.toUtf8().size() < kernelLimit) {
        return shortName;
    }
    const QString program = QString::fromUtf8(commandLine.first(std::max<qsizetype>(0, commandLine.indexOf('\0'))));
    const QString name = program.section(u'/', -1).simplified();
    return name.startsWith(shortName) ? name : shortName;
}
