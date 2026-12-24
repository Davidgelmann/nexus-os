#pragma once

#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusObjectPath>
#include <QHash>
#include <QMutex>
#include <QObject>
#include <QStringList>
#include <QThread>
#include <QVariantMap>

#include <functional>

/// What the pretended package manager has and does. Values can be changed from
/// the test while it runs.
struct MockPackages {
    struct Package {
        QString version;
        bool installed = false;
        /// Of the download. It needs three times as much when installed.
        qulonglong size = 0;
    };
    QHash<QString, Package> packages;
    /// Packages that go away with another one, or because of a new one.
    QHash<QString, QStringList> removedWith;
    QHash<QString, QStringList> removedBy;
    /// PackageKit's number of an error for the next real change, or 0.
    uint nextError = 0;
    /// The same for the simulation of a removal.
    uint nextSimulationError = 0;
    /// Time between two steps of a real change.
    int stepTime = 5;
    /// Methods that change something, and the simulations before them.
    QStringList log;
    /// Versions of updates that wait, by package.
    QHash<QString, QString> newer;
};

/// The parts of org.freedesktop.PackageKit that the store uses.
class MockTransaction : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.PackageKit.Transaction")
    Q_PROPERTY(uint Percentage READ percentage)
    Q_PROPERTY(uint Status READ status)
    Q_PROPERTY(bool AllowCancel READ allowCancel)

public:
    MockTransaction(QDBusConnection bus, QString path, MockPackages *state, QMutex *mutex);

    [[nodiscard]] uint percentage() const { return m_percentage; }
    [[nodiscard]] uint status() const { return m_status; }
    [[nodiscard]] bool allowCancel() const { return true; }

public Q_SLOTS:
    void SetHints(const QStringList &hints);
    void GetPackages(qulonglong filter);
    void Resolve(qulonglong filter, const QStringList &names);
    void GetDetails(const QStringList &ids);
    void InstallPackages(qulonglong flags, const QStringList &ids);
    void RemovePackages(qulonglong flags, const QStringList &ids, bool allowDependents, bool autoremove);
    void RefreshCache(bool force);
    void Cancel();

Q_SIGNALS:
    void Package(uint info, const QString &id, const QString &summary);
    void Details(const QVariantMap &values);
    void ErrorCode(uint code, const QString &details);
    void Finished(uint exit, uint runtime);
    void Destroy();

private:
    void finish(uint exit = 1);
    void fail(uint code, const QString &details);
    void change(uint workStatus, const std::function<void()> &apply);
    /// Every transaction must be able to ask for a password, and only take
    /// packages that are signed.
    [[nodiscard]] bool isSafe(qulonglong flags) const;
    void step(int number, uint workStatus, const std::function<void()> &apply);
    void announce(uint percentage, uint status);
    [[nodiscard]] QString idOf(const QString &name) const;

    QDBusConnection m_bus;
    QString m_path;
    MockPackages *m_state;
    QMutex *m_mutex;
    QStringList m_hints;
    uint m_percentage = 101;
    uint m_status = 0;
    bool m_cancelled = false;
    bool m_finished = false;
};

class MockDaemon : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.PackageKit")

public:
    MockDaemon(QDBusConnection bus, MockPackages *state, QMutex *mutex);

public Q_SLOTS:
    QDBusObjectPath CreateTransaction();

private:
    QDBusConnection m_bus;
    MockPackages *m_state;
    QMutex *m_mutex;
    int m_count = 0;
};

/// Runs the daemon in a thread of its own, as another process would.
class MockPackageKit
{
public:
    MockPackageKit(const QString &address, MockPackages state);
    ~MockPackageKit();
    MockPackageKit(const MockPackageKit &) = delete;
    MockPackageKit &operator=(const MockPackageKit &) = delete;
    MockPackageKit(MockPackageKit &&) = delete;
    MockPackageKit &operator=(MockPackageKit &&) = delete;

    void edit(const std::function<void(MockPackages &)> &change);
    [[nodiscard]] QStringList log();
    [[nodiscard]] bool isInstalled(const QString &name);

private:
    QThread m_thread;
    QMutex m_mutex;
    MockPackages m_state;
    MockDaemon *m_daemon = nullptr;
};
