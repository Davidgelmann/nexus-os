#include "systemmonitor.h"

#include <QtConcurrentRun>

using namespace Qt::StringLiterals;
using procparser::Traffic;

namespace
{

// A minute, and two values that leave the graph on the left and enter on the right.
constexpr int HistoryLength = 62;

void append(QList<double> &history, double value)
{
    history.append(value);
    if (history.size() > HistoryLength) {
        history.removeFirst();
    }
}

double share(double part, double whole)
{
    return whole > 0 ? part / whole : 0;
}

/// Bytes per second of all devices that are in both samples. A device that was
/// plugged in again starts at 0, which must not count as negative.
std::pair<double, double> rates(const QMap<QString, Traffic> &before, const QMap<QString, Traffic> &after,
                                double seconds)
{
    double in = 0;
    double out = 0;
    for (auto it = after.cbegin(); it != after.cend(); ++it) {
        const auto old = before.constFind(it.key());
        if (old == before.cend()) {
            continue;
        }
        in += it->in > old->in ? static_cast<double>(it->in - old->in) : 0;
        out += it->out > old->out ? static_cast<double>(it->out - old->out) : 0;
    }
    return {in / seconds, out / seconds};
}

} // namespace

SystemMonitor::SystemMonitor(QObject *parent)
    : QObject(parent)
{
    m_timer.setInterval(std::chrono::seconds(1));
    // Exact, so the graphs move evenly.
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &SystemMonitor::read);
    connect(&m_watcher, &QFutureWatcher<SystemSample>::finished, this, [this] {
        if (m_active) {
            addSample(m_watcher.result());
        }
    });
}

int SystemMonitor::historyLength()
{
    return HistoryLength;
}

void SystemMonitor::setRoots(const SystemRoots &roots)
{
    m_roots = roots;
    m_last = {};
    clearHistory();
}

void SystemMonitor::setInterval(std::chrono::milliseconds interval)
{
    m_timer.setInterval(interval);
}

void SystemMonitor::setActive(bool active)
{
    if (m_active == active) {
        return;
    }
    m_active = active;
    if (active) {
        m_timer.start();
        read();
    } else {
        m_timer.stop();
    }
    Q_EMIT activeChanged();
}

void SystemMonitor::read()
{
    // A slow sensor makes the next sample late instead of piling up work.
    if (!m_watcher.isRunning()) {
        m_watcher.setFuture(QtConcurrent::run(readSystemSample, m_roots));
    }
}

void SystemMonitor::clearHistory()
{
    for (QList<double> *history : {&m_processor, &m_memory, &m_swap, &m_received, &m_sent, &m_diskRead, &m_diskWrite}) {
        history->clear();
    }
    m_cores.clear();
    m_temperatures.clear();
}

void SystemMonitor::addSample(const SystemSample &sample)
{
    const SystemSample before = std::exchange(m_last, sample);
    const double seconds = std::chrono::duration<double>(sample.time - before.time).count();
    // After a pause the graph would show a gap as if it were one second.
    const double longestStep = 5 * std::chrono::duration<double>(m_timer.intervalAsDuration()).count();
    if (before.cpu.isEmpty() || seconds <= 0 || seconds > longestStep) {
        clearHistory();
        Q_EMIT sampled();
        return;
    }

    append(m_processor, procparser::cpuUsage(before.cpu.value(-1), sample.cpu.value(-1)));
    append(m_memory, share(memoryUsed(), memoryTotal()));
    append(m_swap, share(swapUsed(), swapTotal()));
    const auto [received, sent] = rates(before.network, sample.network, seconds);
    append(m_received, received);
    append(m_sent, sent);
    const auto [diskRead, diskWritten] = rates(before.disks, sample.disks, seconds);
    append(m_diskRead, diskRead);
    append(m_diskWrite, diskWritten);

    // Cores can be switched off while the computer runs.
    m_cores.removeIf([&](const auto &core) { return !sample.cpu.contains(core.key()); });
    for (auto it = sample.cpu.cbegin(); it != sample.cpu.cend(); ++it) {
        if (it.key() >= 0) {
            append(m_cores[it.key()], procparser::cpuUsage(before.cpu.value(it.key(), it.value()), it.value()));
        }
    }
    QMap<QString, QList<double>> temperatures;
    for (const Temperature &temperature : sample.temperatures) {
        QList<double> history = m_temperatures.value(temperature.label);
        append(history, temperature.celsius);
        temperatures.insert(temperature.label, history);
    }
    m_temperatures = temperatures;
    Q_EMIT sampled();
}

QVariantList SystemMonitor::coreHistories() const
{
    QVariantList result;
    for (const QList<double> &history : m_cores) {
        result.append(QVariant::fromValue(history));
    }
    return result;
}

double SystemMonitor::memoryUsed() const
{
    return static_cast<double>(m_last.memory.total - m_last.memory.available);
}

double SystemMonitor::swapUsed() const
{
    return static_cast<double>(m_last.memory.swapTotal - m_last.memory.swapFree);
}

QVariantList SystemMonitor::temperatures() const
{
    QVariantList result;
    for (const Temperature &temperature : m_last.temperatures) {
        result.append(QVariantMap{{u"label"_s, temperature.label},
                                  {u"celsius"_s, temperature.celsius},
                                  {u"critical"_s, temperature.critical},
                                  {u"history"_s, QVariant::fromValue(m_temperatures.value(temperature.label))}});
    }
    return result;
}
