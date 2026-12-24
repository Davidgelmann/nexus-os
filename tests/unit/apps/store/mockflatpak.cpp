#include "mockflatpak.h"

#include <QDBusMessage>
#include <QDBusMetaType>
#include <QTimer>

#include <utility>

using namespace Qt::StringLiterals;

namespace
{

constexpr auto service = "io.github.davidgelmann.Nexus1"_L1;
constexpr auto objectPath = "/io/github/davidgelmann/Nexus1/Flatpak"_L1;
constexpr auto interfaceName = "io.github.davidgelmann.Nexus1.Flatpak"_L1;
constexpr auto errorPrefix = "io.github.davidgelmann.Nexus1.Error."_L1;

} // namespace

MockFlatpakObject::MockFlatpakObject(QDBusConnection bus, MockFlatpakState *state, QMutex *mutex)
    : m_bus(std::move(bus))
    , m_state(state)
    , m_mutex(mutex)
{
    m_bus.registerObject(objectPath, this, QDBusConnection::ExportAllContents);
}

void MockFlatpakObject::announce(const QString &property, const MapList &value)
{
    QDBusMessage message =
        QDBusMessage::createSignal(objectPath, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s);
    message << QString(interfaceName) << QVariantMap{{property, QVariant::fromValue(value)}} << QStringList();
    m_bus.send(message);
}

QString MockFlatpakObject::startJob(const QString &stage, const std::function<void()> &apply)
{
    const QString job = u"job%1"_s.arg(++m_count);
    m_running.append(job);
    if (m_state->stepTime == 0) {
        Q_EMIT JobProgress(job, 0.5, stage);
        end(job, apply);
    } else {
        step(job, 1, stage, apply);
    }
    return job;
}

void MockFlatpakObject::step(const QString &job, int number, const QString &stage, const std::function<void()> &apply)
{
    constexpr int steps = 4;
    QTimer::singleShot(m_state->stepTime, this, [this, job, number, stage, apply] {
        const QMutexLocker lock(m_mutex);
        if (!m_running.contains(job)) {
            return;
        }
        if (number < steps) {
            Q_EMIT JobProgress(job, double(number) / steps, stage);
            step(job, number + 1, stage, apply);
        } else {
            end(job, apply);
        }
    });
}

void MockFlatpakObject::end(const QString &job, const std::function<void()> &apply)
{
    m_running.removeAll(job);
    if (const QString error = std::exchange(m_state->nextError, {}); !error.isEmpty()) {
        Q_EMIT JobFinished(job, false, errorPrefix + error, m_state->nextMessage);
        return;
    }
    apply();
    Q_EMIT JobFinished(job, true, {}, {});
}

QString MockFlatpakObject::Refresh()
{
    const QMutexLocker lock(m_mutex);
    m_state->log.append(u"refresh"_s);
    return startJob(u"downloading"_s, [] {});
}

void MockFlatpakObject::EnableFlathub()
{
    const QMutexLocker lock(m_mutex);
    m_state->log.append(u"enable flathub"_s);
    if (const QString error = std::exchange(m_state->nextError, {}); !error.isEmpty()) {
        sendErrorReply(errorPrefix + error, m_state->nextMessage);
        return;
    }
    m_state->remotes.append({{u"name"_s, u"flathub"_s},
                             {u"title"_s, u"Flathub"_s},
                             {u"url"_s, u"https://dl.flathub.org/repo/"_s},
                             {u"enabled"_s, true}});
    announce(u"Remotes"_s, m_state->remotes);
}

MapList MockFlatpakObject::Search(const QString &text, uint limit)
{
    const QMutexLocker lock(m_mutex);
    MapList results;
    for (const QVariantMap &application : std::as_const(m_state->known)) {
        const bool matches = application.value(u"name"_s).toString().contains(text, Qt::CaseInsensitive) ||
                             application.value(u"id"_s).toString() == text;
        if (matches && results.size() < qsizetype(limit)) {
            QVariantMap result;
            for (const char *key : {"id", "ref", "remote", "name", "summary", "icon", "installed"}) {
                result.insert(QString::fromLatin1(key), application.value(QString::fromLatin1(key)));
            }
            results.append(result);
        }
    }
    return results;
}

QVariantMap MockFlatpakObject::Details(const QString &id)
{
    const QMutexLocker lock(m_mutex);
    for (const QVariantMap &application : std::as_const(m_state->known)) {
        if (application.value(u"id"_s).toString() == id) {
            return application;
        }
    }
    sendErrorReply(errorPrefix + "NotFound"_L1, u"No application with this ID"_s);
    return {};
}

QString MockFlatpakObject::Install(const QString &remote, const QString &ref)
{
    const QMutexLocker lock(m_mutex);
    m_state->log.append("install "_L1 + remote + u' ' + ref);
    return startJob(u"downloading"_s, [this, remote, ref] {
        for (const QVariantMap &application : std::as_const(m_state->known)) {
            if (application.value(u"ref"_s).toString() == ref) {
                m_state->installed.append({{u"ref"_s, ref},
                                           {u"id"_s, application.value(u"id"_s)},
                                           {u"name"_s, application.value(u"name"_s)},
                                           {u"version"_s, application.value(u"version"_s)},
                                           {u"summary"_s, application.value(u"summary"_s)},
                                           {u"icon"_s, application.value(u"icon"_s)},
                                           {u"installedBytes"_s, qulonglong(184000000)},
                                           {u"remote"_s, remote},
                                           {u"kind"_s, u"app"_s}});
            }
        }
        announce(u"Installed"_s, m_state->installed);
    });
}

QString MockFlatpakObject::Uninstall(const QString &ref, bool deleteData)
{
    const QMutexLocker lock(m_mutex);
    m_state->log.append("uninstall "_L1 + ref + (deleteData ? " with data"_L1 : ""_L1));
    return startJob(u"removing"_s, [this, ref] {
        m_state->installed.removeIf([&ref](const QVariantMap &item) { return item.value(u"ref"_s) == ref; });
        announce(u"Installed"_s, m_state->installed);
    });
}

void MockFlatpakObject::CancelJob(const QString &job)
{
    const QMutexLocker lock(m_mutex);
    m_state->log.append("cancel "_L1 + job);
    if (m_running.removeAll(job) > 0) {
        Q_EMIT JobFinished(job, false, errorPrefix + "Cancelled"_L1, u"Cancelled"_s);
    }
}

MockFlatpak::MockFlatpak(const QString &address, MockFlatpakState state)
    : m_state(std::move(state))
{
    qDBusRegisterMetaType<MapList>();
    m_thread.start();
    auto *context = new QObject;
    context->moveToThread(&m_thread);
    QMetaObject::invokeMethod(
        context,
        [this, address] {
            QDBusConnection bus = QDBusConnection::connectToBus(address, u"mock-flatpak"_s);
            m_object = new MockFlatpakObject(bus, &m_state, &m_mutex);
            bus.registerService(service);
        },
        Qt::BlockingQueuedConnection);
    context->deleteLater();
}

MockFlatpak::~MockFlatpak()
{
    QMetaObject::invokeMethod(
        m_object,
        [this] {
            QDBusConnection(u"mock-flatpak"_s).unregisterService(service);
            delete m_object;
            QDBusConnection::disconnectFromBus(u"mock-flatpak"_s);
        },
        Qt::BlockingQueuedConnection);
    m_thread.quit();
    m_thread.wait();
}

void MockFlatpak::edit(const std::function<void(MockFlatpakState &)> &change)
{
    const QMutexLocker lock(&m_mutex);
    change(m_state);
}

QStringList MockFlatpak::log()
{
    const QMutexLocker lock(&m_mutex);
    return m_state.log;
}
