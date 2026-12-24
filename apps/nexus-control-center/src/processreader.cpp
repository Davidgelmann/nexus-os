#include "processreader.h"

#include "systemsample.h"

#include <QDir>

#include <algorithm>
#include <pwd.h>
#include <unistd.h>
#include <vector>

using namespace Qt::StringLiterals;

namespace
{

QString userName(uint id)
{
    constexpr size_t bufferSize = 16384;
    std::vector<char> buffer(bufferSize);
    passwd entry = {};
    passwd *found = nullptr;
    if (getpwuid_r(id, &entry, buffer.data(), buffer.size(), &found) == 0 && found != nullptr) {
        return QString::fromLocal8Bit(found->pw_name);
    }
    return QString::number(id);
}

} // namespace

ProcessList readProcesses(const QString &proc)
{
    ProcessList result;
    result.totalTicks = procparser::cpuTimes(readFile(proc + "/stat"_L1)).value(-1).total;
    QMap<uint, QString> users;
    const QStringList names = QDir(proc).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Unsorted);
    for (const QString &name : names) {
        bool isProcess = false;
        const int pid = name.toInt(&isProcess);
        if (!isProcess) {
            continue;
        }
        const QString folder = proc + u'/' + name;
        const auto stat = procparser::processStat(readFile(folder + "/stat"_L1));
        const auto status = procparser::processStatus(readFile(folder + "/status"_L1));
        if (!stat || !status || stat->pid != pid || stat->kernelThread) {
            continue;
        }
        // It has ended and only waits for its parent to notice.
        if (stat->state == 'Z' || stat->state == 'X') {
            continue;
        }
        const uint user = status->users.constFirst();
        if (!users.contains(user)) {
            users.insert(user, userName(user));
        }
        result.processes.append({.key = {.pid = pid, .startTime = stat->startTime},
                                 .name = procparser::fullName(stat->name, readFile(folder + "/cmdline"_L1)),
                                 .user = users.value(user),
                                 .own = std::ranges::all_of(status->users, [](uint id) { return id == getuid(); }),
                                 .ticks = stat->ticks,
                                 .memory = status->memory});
    }
    return result;
}

void compareProcesses(const ProcessList &before, ProcessList &after)
{
    if (after.totalTicks <= before.totalTicks) {
        return;
    }
    QMap<ProcessKey, quint64> old;
    for (const Process &process : before.processes) {
        old.insert(process.key, process.ticks);
    }
    const auto total = static_cast<double>(after.totalTicks - before.totalTicks);
    for (Process &process : after.processes) {
        const auto known = old.constFind(process.key);
        if (known != old.cend() && process.ticks > *known) {
            process.processor = std::min(1.0, static_cast<double>(process.ticks - *known) / total);
        }
    }
}
