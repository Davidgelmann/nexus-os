#include "mockpackagekit.h"

#include <QDBusMessage>
#include <QTimer>

#include <functional>
#include <utility>

using namespace Qt::StringLiterals;

namespace
{

constexpr auto transactionInterface = "org.freedesktop.PackageKit.Transaction"_L1;
constexpr qulonglong installedFilter = 1ULL << 2;
constexpr qulonglong newestFilter = 1ULL << 16;
constexpr qulonglong onlyTrustedFlag = 1ULL << 1;
constexpr qulonglong simulateFlag = 1ULL << 2;

// PackageKit's numbers.
constexpr uint infoInstalled = 1;
constexpr uint infoAvailable = 2;
constexpr uint infoInstalling = 12;
constexpr uint infoRemoving = 13;
constexpr uint statusRemove = 6;
constexpr uint statusRefresh = 7;
constexpr uint statusInstall = 9;
constexpr uint exitFailed = 2;
constexpr uint exitCancelled = 3;
constexpr uint errorInternal = 4;
constexpr uint errorNotFound = 8;
constexpr uint errorDependencies = 13;
constexpr uint errorCancelled = 17;

QString nameOf(const QString &id)
{
    return id.section(u';', 0, 0);
}

} // namespace

MockTransaction::MockTransaction(QDBusConnection bus, QString path, MockPackages *state, QMutex *mutex)
    : m_bus(std::move(bus))
    , m_path(std::move(path))
    , m_state(state)
    , m_mutex(mutex)
{
    m_bus.registerObject(m_path, this, QDBusConnection::ExportAllContents);
}

void MockTransaction::SetHints(const QStringList &hints)
{
    m_hints = hints;
}

bool MockTransaction::isSafe(qulonglong flags) const
{
    return (flags & onlyTrustedFlag) != 0 && m_hints.contains(u"interactive=true"_s);
}

QString MockTransaction::idOf(const QString &name) const
{
    const auto package = m_state->packages.value(name);
    return name + u';' + package.version + ";amd64;"_L1 +
           (package.installed ? "manual:ubuntu-resolute-main"_L1 : "ubuntu-resolute-universe"_L1);
}

void MockTransaction::finish(uint exit)
{
    if (std::exchange(m_finished, true)) {
        return;
    }
    // The real daemon also answers the method before it finishes.
    QTimer::singleShot(0, this, [this, exit] {
        Q_EMIT Finished(exit, 1);
        Q_EMIT Destroy();
        // Qt sends the signals from another thread and drops those of an object
        // that is gone by then.
        QTimer::singleShot(500, this, &QObject::deleteLater);
    });
}

void MockTransaction::fail(uint code, const QString &details)
{
    Q_EMIT ErrorCode(code, details);
    finish(code == errorCancelled ? exitCancelled : exitFailed);
}

void MockTransaction::GetPackages(qulonglong filter)
{
    const QMutexLocker lock(m_mutex);
    for (auto package = m_state->packages.cbegin(); package != m_state->packages.cend(); ++package) {
        if ((filter & installedFilter) == 0 || package->installed) {
            Q_EMIT Package(package->installed ? infoInstalled : infoAvailable, idOf(package.key()), {});
        }
    }
    finish();
}

void MockTransaction::Resolve(qulonglong filter, const QStringList &names)
{
    const QMutexLocker lock(m_mutex);
    for (const QString &name : names) {
        if ((filter & newestFilter) != 0 && m_state->newer.contains(name)) {
            Q_EMIT Package(infoAvailable, name + u';' + m_state->newer.value(name) + ";amd64;ubuntu"_L1, {});
        } else if (m_state->packages.contains(name) &&
                   ((filter & installedFilter) == 0 || m_state->packages.value(name).installed)) {
            Q_EMIT Package(m_state->packages.value(name).installed ? infoInstalled : infoAvailable, idOf(name), {});
        }
    }
    finish();
}

void MockTransaction::GetDetails(const QStringList &ids)
{
    const QMutexLocker lock(m_mutex);
    for (const QString &id : ids) {
        Q_EMIT Details({{u"package-id"_s, id},
                        {u"size"_s, 3 * m_state->packages.value(nameOf(id)).size},
                        {u"download-size"_s, m_state->packages.value(nameOf(id)).size}});
    }
    finish();
}

void MockTransaction::InstallPackages(qulonglong flags, const QStringList &ids)
{
    const QMutexLocker lock(m_mutex);
    const QString name = nameOf(ids.value(0));
    const bool simulate = (flags & simulateFlag) != 0;
    m_state->log.append((simulate ? "simulate install "_L1 : "install "_L1) + name);
    const QStringList removed = m_state->removedBy.value(name);
    if (!isSafe(flags)) {
        fail(errorInternal, u"Needs only-trusted and interactive=true"_s);
        return;
    }
    if (!m_state->packages.contains(name)) {
        fail(errorNotFound, u"No such package"_s);
        return;
    }
    if (simulate) {
        Q_EMIT Package(infoInstalling, idOf(name), {});
        for (const QString &other : removed) {
            Q_EMIT Package(infoRemoving, idOf(other), {});
        }
        finish();
        return;
    }
    change(statusInstall, [this, name, removed] {
        m_state->packages[name].installed = true;
        for (const QString &other : removed) {
            m_state->packages[other].installed = false;
        }
    });
}

void MockTransaction::RemovePackages(qulonglong flags, const QStringList &ids, bool allowDependents,
                                     bool /*autoremove*/)
{
    const QMutexLocker lock(m_mutex);
    const QString name = nameOf(ids.value(0));
    const bool simulate = (flags & simulateFlag) != 0;
    m_state->log.append((simulate ? "simulate remove "_L1 : "remove "_L1) + name);
    const QStringList removed = m_state->removedWith.value(name);
    if (!isSafe(flags)) {
        fail(errorInternal, u"Needs only-trusted and interactive=true"_s);
        return;
    }
    if (const uint error = simulate ? std::exchange(m_state->nextSimulationError, 0) : 0; error != 0) {
        fail(error, u"The test asked for this"_s);
        return;
    }
    if (!removed.isEmpty() && !allowDependents) {
        fail(errorDependencies, u"Other packages need it"_s);
        return;
    }
    if (simulate) {
        Q_EMIT Package(infoRemoving, idOf(name), {});
        for (const QString &other : removed) {
            Q_EMIT Package(infoRemoving, idOf(other), {});
        }
        finish();
        return;
    }
    change(statusRemove, [this, name, removed] {
        m_state->packages[name].installed = false;
        for (const QString &other : removed) {
            m_state->packages[other].installed = false;
        }
    });
}

void MockTransaction::RefreshCache(bool /*force*/)
{
    const QMutexLocker lock(m_mutex);
    m_state->log.append(u"refresh"_s);
    change(statusRefresh, [] {});
}

void MockTransaction::Cancel()
{
    m_cancelled = true;
    if (!m_finished) {
        fail(errorCancelled, u"Cancelled"_s);
    }
}

void MockTransaction::change(uint workStatus, const std::function<void()> &apply)
{
    if (const uint error = std::exchange(m_state->nextError, 0); error != 0) {
        fail(error, u"The test asked for this"_s);
        return;
    }
    step(1, workStatus, apply);
}

void MockTransaction::step(int number, uint workStatus, const std::function<void()> &apply)
{
    constexpr int steps = 4;
    QTimer::singleShot(m_state->stepTime, this, [this, number, workStatus, apply] {
        const QMutexLocker lock(m_mutex);
        if (m_cancelled) {
            return;
        }
        if (number < steps) {
            announce(uint(100 * number / steps), workStatus);
            step(number + 1, workStatus, apply);
        } else {
            apply();
            finish();
        }
    });
}

void MockTransaction::announce(uint percentage, uint status)
{
    m_percentage = percentage;
    m_status = status;
    QDBusMessage message =
        QDBusMessage::createSignal(m_path, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s);
    message << QString(transactionInterface)
            << QVariantMap{{u"Percentage"_s, percentage}, {u"Status"_s, status}, {u"AllowCancel"_s, true}}
            << QStringList();
    m_bus.send(message);
}

MockDaemon::MockDaemon(QDBusConnection bus, MockPackages *state, QMutex *mutex)
    : m_bus(std::move(bus))
    , m_state(state)
    , m_mutex(mutex)
{
    m_bus.registerObject(u"/org/freedesktop/PackageKit"_s, this, QDBusConnection::ExportAllContents);
}

QDBusObjectPath MockDaemon::CreateTransaction()
{
    const QString path = u"/%1_test"_s.arg(++m_count);
    auto *transaction = new MockTransaction(m_bus, path, m_state, m_mutex);
    transaction->setParent(this);
    return QDBusObjectPath(path);
}

MockPackageKit::MockPackageKit(const QString &address, MockPackages state)
    : m_state(std::move(state))
{
    m_thread.start();
    auto *context = new QObject;
    context->moveToThread(&m_thread);
    QMetaObject::invokeMethod(
        context,
        [this, address] {
            QDBusConnection bus = QDBusConnection::connectToBus(address, u"mock-packagekit"_s);
            m_daemon = new MockDaemon(bus, &m_state, &m_mutex);
            bus.registerService(u"org.freedesktop.PackageKit"_s);
        },
        Qt::BlockingQueuedConnection);
    context->deleteLater();
}

MockPackageKit::~MockPackageKit()
{
    QMetaObject::invokeMethod(
        m_daemon,
        [this] {
            QDBusConnection(u"mock-packagekit"_s).unregisterService(u"org.freedesktop.PackageKit"_s);
            delete m_daemon;
            QDBusConnection::disconnectFromBus(u"mock-packagekit"_s);
        },
        Qt::BlockingQueuedConnection);
    m_thread.quit();
    m_thread.wait();
}

void MockPackageKit::edit(const std::function<void(MockPackages &)> &change)
{
    const QMutexLocker lock(&m_mutex);
    change(m_state);
}

QStringList MockPackageKit::log()
{
    const QMutexLocker lock(&m_mutex);
    return m_state.log;
}

bool MockPackageKit::isInstalled(const QString &name)
{
    const QMutexLocker lock(&m_mutex);
    return m_state.packages.value(name).installed;
}
