#pragma once

#include "procparser.h"

#include <QList>
#include <QMap>
#include <QString>

#include <chrono>
#include <optional>

/// Where the kernel's files are. Tests point it to fixtures.
struct SystemRoots {
    QString proc = QStringLiteral("/proc");
    QString sys = QStringLiteral("/sys");
};

struct Temperature {
    QString label;
    double celsius = 0;
    /// The part is too hot from here on. 0: not known.
    double critical = 0;
};

struct Battery {
    /// 0 to 100
    int level = 0;
    /// The kernel's word, for example "Charging".
    QString state;
};

/// All counters and values of one moment.
struct SystemSample {
    std::chrono::steady_clock::time_point time;
    QMap<int, procparser::CpuTimes> cpu;
    procparser::Memory memory;
    QMap<QString, procparser::Traffic> network;
    QMap<QString, procparser::Traffic> disks;
    double uptime = 0;
    QList<Temperature> temperatures;
    std::optional<Battery> battery;
};

/// Content of a small file, or empty.
QByteArray readFile(const QString &path);

/// Reads the files. Some sensors answer slowly, so do not call it from the
/// user interface's thread.
SystemSample readSystemSample(const SystemRoots &roots);
