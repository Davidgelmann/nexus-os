#pragma once

#include "systemsample.h"

#include <QFutureWatcher>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>

/// Live values of the computer, once a second while `active`. Rates and usage
/// need two samples, so they are 0 at first.
class SystemMonitor : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    /// Set it only while somebody can see the values.
    Q_PROPERTY(bool active READ isActive WRITE setActive NOTIFY activeChanged)
    /// Longest history. Lists of values start with the oldest one.
    Q_PROPERTY(int historyLength READ historyLength CONSTANT)
    /// Values are there.
    Q_PROPERTY(bool ready READ isReady NOTIFY sampled)
    /// Shares from 0 to 1.
    Q_PROPERTY(double processor READ processor NOTIFY sampled)
    Q_PROPERTY(QList<double> processorHistory READ processorHistory NOTIFY sampled)
    Q_PROPERTY(int coreCount READ coreCount NOTIFY sampled)
    /// One history for each core.
    Q_PROPERTY(QVariantList coreHistories READ coreHistories NOTIFY sampled)
    /// Bytes.
    Q_PROPERTY(double memoryUsed READ memoryUsed NOTIFY sampled)
    Q_PROPERTY(double memoryTotal READ memoryTotal NOTIFY sampled)
    Q_PROPERTY(QList<double> memoryHistory READ memoryHistory NOTIFY sampled)
    Q_PROPERTY(double swapUsed READ swapUsed NOTIFY sampled)
    Q_PROPERTY(double swapTotal READ swapTotal NOTIFY sampled)
    Q_PROPERTY(QList<double> swapHistory READ swapHistory NOTIFY sampled)
    /// Bytes per second.
    Q_PROPERTY(QList<double> receivedHistory READ receivedHistory NOTIFY sampled)
    Q_PROPERTY(QList<double> sentHistory READ sentHistory NOTIFY sampled)
    Q_PROPERTY(QList<double> diskReadHistory READ diskReadHistory NOTIFY sampled)
    Q_PROPERTY(QList<double> diskWriteHistory READ diskWriteHistory NOTIFY sampled)
    /// Objects with label, celsius, critical and history.
    Q_PROPERTY(QVariantList temperatures READ temperatures NOTIFY sampled)
    Q_PROPERTY(double uptime READ uptime NOTIFY sampled)
    /// -1: no battery.
    Q_PROPERTY(int batteryLevel READ batteryLevel NOTIFY sampled)
    Q_PROPERTY(QString batteryState READ batteryState NOTIFY sampled)

public:
    explicit SystemMonitor(QObject *parent = nullptr);

    void setRoots(const SystemRoots &roots);
    void setInterval(std::chrono::milliseconds interval);
    /// Takes in one sample. The timer does this, and tests.
    void addSample(const SystemSample &sample);

    [[nodiscard]] bool isActive() const { return m_active; }
    void setActive(bool active);
    [[nodiscard]] static int historyLength();
    [[nodiscard]] bool isReady() const { return !m_processor.isEmpty(); }
    [[nodiscard]] double processor() const { return m_processor.isEmpty() ? 0 : m_processor.constLast(); }
    [[nodiscard]] QList<double> processorHistory() const { return m_processor; }
    [[nodiscard]] int coreCount() const { return static_cast<int>(m_cores.size()); }
    [[nodiscard]] QVariantList coreHistories() const;
    [[nodiscard]] double memoryUsed() const;
    [[nodiscard]] double memoryTotal() const { return static_cast<double>(m_last.memory.total); }
    [[nodiscard]] QList<double> memoryHistory() const { return m_memory; }
    [[nodiscard]] double swapUsed() const;
    [[nodiscard]] double swapTotal() const { return static_cast<double>(m_last.memory.swapTotal); }
    [[nodiscard]] QList<double> swapHistory() const { return m_swap; }
    [[nodiscard]] QList<double> receivedHistory() const { return m_received; }
    [[nodiscard]] QList<double> sentHistory() const { return m_sent; }
    [[nodiscard]] QList<double> diskReadHistory() const { return m_diskRead; }
    [[nodiscard]] QList<double> diskWriteHistory() const { return m_diskWrite; }
    [[nodiscard]] QVariantList temperatures() const;
    [[nodiscard]] double uptime() const { return m_last.uptime; }
    [[nodiscard]] int batteryLevel() const { return m_last.battery ? m_last.battery->level : -1; }
    [[nodiscard]] QString batteryState() const { return m_last.battery ? m_last.battery->state : QString(); }

Q_SIGNALS:
    void activeChanged();
    void sampled();

private:
    void read();
    void clearHistory();

    SystemRoots m_roots;
    bool m_active = false;
    QTimer m_timer;
    QFutureWatcher<SystemSample> m_watcher;
    SystemSample m_last;
    QList<double> m_processor, m_memory, m_swap, m_received, m_sent, m_diskRead, m_diskWrite;
    QMap<int, QList<double>> m_cores;
    QMap<QString, QList<double>> m_temperatures;
};
