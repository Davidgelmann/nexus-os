#include "systemsample.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>

using namespace Qt::StringLiterals;

namespace
{

QString readLine(const QString &path)
{
    return QString::fromUtf8(readFile(path)).trimmed();
}

/// Entries of `folder` that belong to real hardware and not to a loop device, a
/// bridge or a tunnel, whose traffic would be counted twice.
QSet<QString> hardwareEntries(const QString &folder)
{
    QSet<QString> result;
    const QStringList names = QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &name : names) {
        if (QFile::exists(folder + u'/' + name + "/device"_L1)) {
            result.insert(name);
        }
    }
    return result;
}

QMap<QString, procparser::Traffic> readNetwork(const SystemRoots &roots)
{
    QMap<QString, procparser::Traffic> all = procparser::networkTraffic(readFile(roots.proc + "/net/dev"_L1));
    const QSet<QString> hardware = hardwareEntries(roots.sys + "/class/net"_L1);
    // A container has only virtual interfaces.
    all.removeIf([&](const auto &entry) {
        return hardware.isEmpty() ? entry.key() == "lo"_L1 : !hardware.contains(entry.key());
    });
    return all;
}

/// Name for a sensor, or empty for one that says nothing new.
QString temperatureLabel(const QString &chip, const QString &label)
{
    if (chip == "coretemp"_L1) {
        return label.startsWith("Core "_L1) ? QString() : QCoreApplication::translate("Temperature", "Processor");
    }
    if (chip == "k10temp"_L1 || chip == "zenpower"_L1 || chip == "cpu_thermal"_L1) {
        return label.startsWith("Tccd"_L1) || label == "Tdie"_L1
                   ? QString()
                   : QCoreApplication::translate("Temperature", "Processor");
    }
    if (chip == "nvme"_L1 || chip == "drivetemp"_L1) {
        return label.isEmpty() || label == "Composite"_L1 ? QCoreApplication::translate("Temperature", "Disk")
                                                          : QString();
    }
    if (chip == "amdgpu"_L1 || chip == "radeon"_L1 || chip == "nouveau"_L1 || chip == "xe"_L1) {
        return label.isEmpty() || label == "edge"_L1 || label == "pkg"_L1
                   ? QCoreApplication::translate("Temperature", "Graphics")
                   : QString();
    }
    return label.isEmpty() ? chip : chip + u' ' + label;
}

QList<Temperature> readTemperatures(const SystemRoots &roots)
{
    constexpr double thousandth = 1000;
    constexpr double coldest = -50;
    constexpr double hottest = 150;
    QList<Temperature> result;
    QMap<QString, int> uses;
    const QDir chips(roots.sys + "/class/hwmon"_L1);
    const QStringList chipNames = chips.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &chipName : chipNames) {
        const QDir chip(chips.filePath(chipName));
        const QStringList inputs = chip.entryList({u"temp*_input"_s}, QDir::Files, QDir::Name);
        for (const QString &input : inputs) {
            const QString prefix = chip.filePath(input.chopped(5));
            bool valid = false;
            const double celsius = readLine(prefix + "input"_L1).toDouble(&valid) / thousandth;
            // A sensor that is not connected reports 0 or nonsense.
            if (!valid || celsius <= coldest || celsius >= hottest || celsius == 0) {
                continue;
            }
            QString label = temperatureLabel(readLine(chip.filePath(u"name"_s)), readLine(prefix + "label"_L1));
            if (label.isEmpty()) {
                continue;
            }
            const int use = ++uses[label];
            if (use > 1) {
                label += u' ' + QString::number(use);
            }
            result.append(
                {.label = label, .celsius = celsius, .critical = readLine(prefix + "crit"_L1).toDouble() / thousandth});
        }
    }
    return result;
}

std::optional<Battery> readBattery(const SystemRoots &roots)
{
    const QDir supplies(roots.sys + "/class/power_supply"_L1);
    const QStringList names = supplies.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &name : names) {
        const QString path = supplies.filePath(name);
        // Scope is "Device" for the battery of a mouse or a headset.
        if (readLine(path + "/type"_L1) != "Battery"_L1 || readLine(path + "/scope"_L1) == "Device"_L1) {
            continue;
        }
        bool valid = false;
        const int level = readLine(path + "/capacity"_L1).toInt(&valid);
        if (valid) {
            return Battery{.level = qBound(0, level, 100), .state = readLine(path + "/status"_L1)};
        }
    }
    return std::nullopt;
}

} // namespace

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

SystemSample readSystemSample(const SystemRoots &roots)
{
    SystemSample sample;
    sample.time = std::chrono::steady_clock::now();
    sample.cpu = procparser::cpuTimes(readFile(roots.proc + "/stat"_L1));
    sample.memory = procparser::memory(readFile(roots.proc + "/meminfo"_L1));
    sample.network = readNetwork(roots);
    sample.disks =
        procparser::diskTraffic(readFile(roots.proc + "/diskstats"_L1), hardwareEntries(roots.sys + "/block"_L1));
    sample.uptime = procparser::uptime(readFile(roots.proc + "/uptime"_L1));
    sample.temperatures = readTemperatures(roots);
    sample.battery = readBattery(roots);
    return sample;
}
