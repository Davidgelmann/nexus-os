#pragma once

#include <QDBusConnection>
#include <QDBusContext>
#include <QMutex>
#include <QObject>
#include <QStringList>
#include <QThread>
#include <QVariantMap>

#include <functional>

using MapList = QList<QVariantMap>;
Q_DECLARE_METATYPE(MapList)

struct MockFlatpakState {
    MapList remotes;
    MapList installed;
    /// What Search and Details know, with the keys of Details.
    MapList known;
    /// D-Bus error name without its prefix, for the next job. Empty: none.
    QString nextError;
    QString nextMessage;
    /// Time between two steps of a job. 0: the job ends before the method
    /// that started it returns, which the contract allows.
    int stepTime = 5;
    QStringList log;
};

/// The NEXUS Flatpak service, with the types of its contract.
class MockFlatpakObject : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.davidgelmann.Nexus1.Flatpak")
    Q_PROPERTY(bool Available READ available)
    Q_PROPERTY(MapList Remotes READ remotes)
    Q_PROPERTY(MapList Installed READ installed)
    Q_PROPERTY(MapList Updates READ none)
    Q_PROPERTY(MapList Jobs READ none)

public:
    MockFlatpakObject(QDBusConnection bus, MockFlatpakState *state, QMutex *mutex);

    [[nodiscard]] bool available() const { return true; }
    [[nodiscard]] MapList remotes() const { return m_state->remotes; }
    [[nodiscard]] MapList installed() const { return m_state->installed; }
    [[nodiscard]] MapList none() const { return {}; }

public Q_SLOTS:
    QString Refresh();
    void EnableFlathub();
    MapList Search(const QString &text, uint limit);
    QVariantMap Details(const QString &id);
    QString Install(const QString &remote, const QString &ref);
    QString Uninstall(const QString &ref, bool deleteData);
    void CancelJob(const QString &job);

Q_SIGNALS:
    void JobProgress(const QString &job, double fraction, const QString &stage);
    void JobFinished(const QString &job, bool success, const QString &error, const QString &message);

private:
    QString startJob(const QString &stage, const std::function<void()> &apply);
    void step(const QString &job, int number, const QString &stage, const std::function<void()> &apply);
    void end(const QString &job, const std::function<void()> &apply);
    void announce(const QString &property, const MapList &value);

    QDBusConnection m_bus;
    MockFlatpakState *m_state;
    QMutex *m_mutex;
    QStringList m_running;
    int m_count = 0;
};

/// Runs the service in a thread of its own, as another process would.
class MockFlatpak
{
public:
    MockFlatpak(const QString &address, MockFlatpakState state);
    ~MockFlatpak();
    MockFlatpak(const MockFlatpak &) = delete;
    MockFlatpak &operator=(const MockFlatpak &) = delete;
    MockFlatpak(MockFlatpak &&) = delete;
    MockFlatpak &operator=(MockFlatpak &&) = delete;

    void edit(const std::function<void(MockFlatpakState &)> &change);
    [[nodiscard]] QStringList log();

private:
    QThread m_thread;
    QMutex m_mutex;
    MockFlatpakState m_state;
    MockFlatpakObject *m_object = nullptr;
};
