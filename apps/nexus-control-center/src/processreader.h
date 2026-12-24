#pragma once

#include <QList>
#include <QMap>
#include <QString>

/// One process. PIDs are used again, so only `pid` and `startTime` together
/// name a process.
struct ProcessKey {
    int pid = 0;
    quint64 startTime = 0;

    friend auto operator<=>(const ProcessKey &, const ProcessKey &) = default;
};

struct Process {
    ProcessKey key;
    QString name;
    QString user;
    /// Belongs to the user who runs this program.
    bool own = false;
    quint64 ticks = 0;
    /// Share of the whole computer from 0 to 1.
    double processor = 0;
    /// Bytes in memory, including parts shared with others.
    quint64 memory = 0;
};

struct ProcessList {
    QList<Process> processes;
    /// Ticks of all processors, to compare `Process::ticks` with.
    quint64 totalTicks = 0;
};

/// Reads all programs. Threads of the kernel and processes
/// that have ended are left out. Processes that end
/// meanwhile are skipped. `proc` is /proc or a fixture.
ProcessList readProcesses(const QString &proc);

/// Fills in `Process::processor` from an earlier list.
void compareProcesses(const ProcessList &before, ProcessList &after);
