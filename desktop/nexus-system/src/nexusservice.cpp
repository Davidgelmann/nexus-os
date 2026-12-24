#include "nexusservice.h"

#include "dbusvalues.h"
#include "servicevalues.h"

#include <QDBusConnection>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QtQml/qqmlinfo.h>

#include <limits>

namespace
{
const QString busService = QStringLiteral("org.freedesktop.DBus");
const QString busPath = QStringLiteral("/org/freedesktop/DBus");
const QString propertiesInterface = QStringLiteral("org.freedesktop.DBus.Properties");
const QString nameOwnerChanged = QStringLiteral("NameOwnerChanged");
const QString propertiesChanged = QStringLiteral("PropertiesChanged");

// libdbus takes this as "never". A call may wait for a password or a download;
// if the service dies, the bus answers in its place.
constexpr int noTimeout = std::numeric_limits<int>::max();
// Enough for every job whose reply is still on the way.
constexpr qsizetype rememberedJobs = 64;
} // namespace

NexusService::NexusService(QObject *parent)
    : QObject(parent)
    , m_values(new ServiceValues(this))
{
}

QVariant NexusService::values() const
{
    return QVariant::fromValue<QObject *>(m_values);
}

QDBusConnection NexusService::bus() const
{
    return m_description.systemBus ? QDBusConnection::systemBus() : QDBusConnection::sessionBus();
}

void NexusService::setService(const QString &service)
{
    if (service == m_service) {
        return;
    }
    // Everything is switched before the first signal, so that a handler which
    // changes the service again finds no mixture of two services.
    const bool wasRunning = !m_owner.isEmpty();
    const bool wasReady = isReady();
    if (m_description.isValid()) {
        subscribe(false);
    }
    delete std::exchange(m_ownerQuery, nullptr);
    forgetOwner();
    m_state = State::Unavailable;
    ++m_generation;
    m_service = service;
    m_description = InterfaceDescription::load(service);
    // Names cannot be removed from a property map, so each service has its own.
    m_values->deleteLater();
    m_values = new ServiceValues(this);
    resetValues();
    if (m_description.isValid()) {
        if (!bus().isConnected()) {
            qmlWarning(this) << "No connection to the " << (m_description.systemBus ? "system" : "session")
                             << " bus: " << bus().lastError().message();
        }
        subscribe(true);
        // The bus answers this before it passes on anything the service sends
        // later, so no signal is missed. GetAll starts the service.
        QDBusMessage query =
            QDBusMessage::createMethodCall(busService, busPath, busService, QStringLiteral("GetNameOwner"));
        query << m_description.busName;
        m_ownerQuery = new QDBusPendingCallWatcher(bus().asyncCall(query, noTimeout), this);
        connect(m_ownerQuery, &QDBusPendingCallWatcher::finished, this, &NexusService::takeOwner);
        load();
    } else if (!service.isEmpty()) {
        qmlWarning(this) << "Unknown service \"" << service
                         << "\". Known: " << InterfaceDescription::services().join(QStringLiteral(", "));
    }
    // All of them, even if a handler changes the service: they only say "look
    // again", and the change inside the handler does not repeat the first two.
    if (wasRunning) {
        Q_EMIT lost();
    }
    if (wasReady) {
        Q_EMIT readyChanged();
    }
    Q_EMIT serviceChanged();
    Q_EMIT valuesChanged();
}

// The sender is left empty and checked in the slots. With a sender, Qt would
// wait for the bus to tell its owner.
void NexusService::subscribe(bool enable)
{
    QDBusConnection connection = bus();
    const auto update = [&](const QString &path, const QString &interface, const QString &name,
                            const QStringList &match, const char *slot) {
        return enable ? connection.connect(QString(), path, interface, name, match, QString(), this, slot)
                      : connection.disconnect(QString(), path, interface, name, match, QString(), this, slot);
    };
    bool ok =
        update(busPath, busService, nameOwnerChanged, {m_description.busName}, SLOT(onNameOwnerChanged(QDBusMessage)));
    ok &= update(m_description.path, propertiesInterface, propertiesChanged, {m_description.interface},
                 SLOT(onPropertiesChanged(QDBusMessage)));
    for (const QString &name : std::as_const(m_description.signalNames)) {
        ok &= update(m_description.path, m_description.interface, name, {}, SLOT(onSignal(QDBusMessage)));
    }
    if (enable && !ok && connection.isConnected()) {
        qmlWarning(this) << "Cannot listen to " << m_description.interface;
    }
}

// Qt can announce a reply later than signals that arrived after it. So whatever
// needs the owner calls this first; the reply itself is there in time.
void NexusService::takeOwner()
{
    if (!m_ownerQuery || !m_ownerQuery->isFinished()) {
        return;
    }
    QDBusPendingCallWatcher *query = std::exchange(m_ownerQuery, nullptr);
    query->deleteLater();
    // An error means that it does not run yet. NameOwnerChanged follows.
    if (!query->isError()) {
        setOwner(query->reply().arguments().value(0).toString());
    }
}

void NexusService::onNameOwnerChanged(const QDBusMessage &message)
{
    // Without this check any program could announce itself as the service.
    if (message.service() == busService && m_description.isValid() &&
        message.arguments().value(0).toString() == m_description.busName) {
        // This says all that the query could, and may be newer.
        delete std::exchange(m_ownerQuery, nullptr);
        setOwner(message.arguments().value(2).toString());
    }
}

void NexusService::forgetOwner()
{
    m_owner.clear();
    delete std::exchange(m_loading, nullptr);
    m_changedWhileLoading.clear();
    m_loadAgain = false;
    m_jobs.clear();
    m_finishedJobs.clear();
}

void NexusService::setOwner(const QString &owner)
{
    if (owner == m_owner) {
        return;
    }
    if (!m_owner.isEmpty()) {
        forgetOwner();
        if (!setState(State::Unavailable) || !resetValues()) {
            return;
        }
        const int generation = m_generation;
        Q_EMIT lost();
        if (generation != m_generation) {
            return;
        }
    }
    m_owner = owner;
    // The request that started the service is still open and will be answered.
    if (!m_owner.isEmpty() && !m_loading) {
        load();
    }
}

void NexusService::load()
{
    m_changedWhileLoading.clear();
    m_loadAgain = false;
    // While values are read again, the known ones stay valid.
    if (!isReady()) {
        m_state = State::Loading;
    }
    QDBusMessage message = QDBusMessage::createMethodCall(m_description.busName, m_description.path,
                                                          propertiesInterface, QStringLiteral("GetAll"));
    message << m_description.interface;
    m_loading = new QDBusPendingCallWatcher(bus().asyncCall(message, noTimeout), this);
    connect(m_loading, &QDBusPendingCallWatcher::finished, this, &NexusService::onLoaded);
}

void NexusService::onLoaded(QDBusPendingCallWatcher *watcher)
{
    takeOwner();
    m_loading = nullptr;
    watcher->deleteLater();
    if (watcher->isError()) {
        // Tried again when the service appears on the bus.
        qmlWarning(this) << "Cannot read " << m_description.interface << ": " << watcher->error().message();
        if (!isReady() && setState(State::Unavailable)) {
            Q_EMIT loadFailed();
        }
        return;
    }
    QVariantMap values = DBusValues::toPlain(watcher->reply().arguments().value(0)).toMap();
    values.insert(m_changedWhileLoading);
    if (apply(values) && setState(State::Ready) && m_loadAgain) {
        load();
    }
}

void NexusService::onPropertiesChanged(const QDBusMessage &message)
{
    takeOwner();
    if (m_owner.isEmpty() || message.service() != m_owner || (!isReady() && !m_loading)) {
        return;
    }
    const QVariantList arguments = message.arguments();
    if (arguments.value(0).toString() != m_description.interface) {
        return;
    }
    const QVariantMap changed = DBusValues::toPlain(arguments.value(1)).toMap();
    // Changed, but sent without the new value.
    const QStringList invalidated = arguments.value(2).toStringList();
    if (m_loading) {
        m_changedWhileLoading.insert(changed);
        for (const QString &name : invalidated) {
            m_changedWhileLoading.remove(name);
        }
        m_loadAgain |= !invalidated.isEmpty();
    }
    if (isReady() && apply(changed) && !invalidated.isEmpty() && !m_loading) {
        load();
    }
}

bool NexusService::apply(const QVariantMap &values)
{
    const int generation = m_generation;
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        if (m_description.properties.contains(it.key())) {
            m_values->update(it.key(), it.value());
            if (generation != m_generation) {
                return false;
            }
        }
    }
    return true;
}

bool NexusService::resetValues()
{
    QVariantMap defaults;
    for (auto it = m_description.properties.cbegin(); it != m_description.properties.cend(); ++it) {
        defaults.insert(it.key(), DBusValues::defaultFor(it->type));
    }
    return apply(defaults);
}

bool NexusService::setState(State state)
{
    const int generation = m_generation;
    const bool wasReady = isReady();
    m_state = state;
    if (isReady() != wasReady) {
        Q_EMIT readyChanged();
    }
    return generation == m_generation;
}

void NexusService::onSignal(const QDBusMessage &message)
{
    takeOwner();
    if (m_owner.isEmpty() || message.service() != m_owner) {
        return;
    }
    const QVariantList args = DBusValues::toPlain(message.arguments()).toList();
    recordJob(message.member(), args);
    QJSEngine *engine = qjsEngine(this);
    Q_EMIT notified(message.member(), engine ? DBusValues::toScript(*engine, args) : QJSValue());
}

void NexusService::recordJob(const QString &name, const QVariantList &args)
{
    const QString job = args.value(0).toString();
    if (name == u"JobProgress") {
        JobState &state = m_jobs[job];
        state.fraction = args.value(1).toDouble();
        state.stage = args.value(2).toString();
    } else if (name == u"JobFinished") {
        JobState &state = m_jobs[job];
        state.finished = true;
        state.success = args.value(1).toBool();
        const QString error = args.value(2).toString();
        state.error = error.isEmpty() ? QString() : DBusValues::shortErrorName(error);
        state.message = args.value(3).toString();
        if (state.success) {
            state.fraction = 1;
        }
        m_finishedJobs.append(job);
        if (m_finishedJobs.size() > rememberedJobs) {
            m_jobs.remove(m_finishedJobs.takeFirst());
        }
    }
}

std::optional<NexusService::JobState> NexusService::jobState(const QString &job) const
{
    if (const auto known = m_jobs.constFind(job); known != m_jobs.cend()) {
        return *known;
    }
    // Started before this program, for example by another window.
    const QVariantList running = m_values->plain(QStringLiteral("Jobs")).toList();
    for (const QVariant &entry : running) {
        const QVariantMap map = entry.toMap();
        if (map.value(QStringLiteral("id")).toString() == job) {
            return JobState{.fraction = map.value(QStringLiteral("fraction"), -1).toDouble(),
                            .stage = map.value(QStringLiteral("stage")).toString()};
        }
    }
    return std::nullopt;
}

void NexusService::set(const QString &name, const QJSValue &value, const QJSValue &callback)
{
    const QString what = QStringLiteral("set(\"%1\")").arg(name);
    if (!m_description.isValid()) {
        fail(what, QStringLiteral("There is no service \"%1\"").arg(m_service), callback);
        return;
    }
    const auto property = m_description.properties.constFind(name);
    if (property == m_description.properties.cend()) {
        fail(what, QStringLiteral("%1 has no property \"%2\"").arg(m_service, name), callback);
        return;
    }
    if (!property->writable) {
        fail(what, QStringLiteral("The property is read-only"), callback);
        return;
    }
    const std::optional<QVariant> converted = DBusValues::toDBus(value.toVariant(), property->type);
    if (!converted) {
        fail(what, QStringLiteral("The value does not fit the D-Bus type \"%1\"").arg(property->type), callback);
        m_values->announce(name);
        return;
    }
    QDBusMessage message = QDBusMessage::createMethodCall(m_description.busName, m_description.path,
                                                          propertiesInterface, QStringLiteral("Set"));
    message << m_description.interface << name << QVariant::fromValue(QDBusVariant(*converted));
    send(message, what, callback, name);
}

void NexusService::call(const QString &method, const QJSValue &args, const QJSValue &callback)
{
    const QString what = QStringLiteral("call(\"%1\")").arg(method);
    if (!m_description.isValid()) {
        fail(what, QStringLiteral("There is no service \"%1\"").arg(m_service), callback);
        return;
    }
    const auto description = m_description.methods.constFind(method);
    if (description == m_description.methods.cend()) {
        fail(what, QStringLiteral("%1 has no method \"%2\"").arg(m_service, method), callback);
        return;
    }
    const QVariant list = args.toVariant();
    const bool none = args.isUndefined() || args.isNull();
    if (!none && list.typeId() != QMetaType::QVariantList && list.typeId() != QMetaType::QStringList) {
        fail(what, QStringLiteral("The arguments must be an array"), callback);
        return;
    }
    const QVariantList values = none ? QVariantList() : list.toList();
    const QStringList &types = description->inputTypes;
    if (values.size() != types.size()) {
        fail(what, QStringLiteral("Needs %1 arguments, got %2").arg(types.size()).arg(values.size()), callback);
        return;
    }
    QVariantList converted;
    for (qsizetype i = 0; i < types.size(); ++i) {
        const std::optional<QVariant> value = DBusValues::toDBus(values.at(i), types.at(i));
        if (!value) {
            // The value stays out of the text: it can be a password.
            fail(what,
                 QStringLiteral("Argument \"%1\" does not fit the D-Bus type \"%2\"")
                     .arg(description->inputNames.at(i), types.at(i)),
                 callback);
            return;
        }
        converted.append(*value);
    }
    QDBusMessage message =
        QDBusMessage::createMethodCall(m_description.busName, m_description.path, m_description.interface, method);
    message.setArguments(converted);
    send(message, what, callback, QString(), description->startsJob);
}

void NexusService::send(const QDBusMessage &message, const QString &what, const QJSValue &callback,
                        const QString &property, bool startsJob)
{
    // Lets polkit ask the person for a password.
    QDBusMessage request = message;
    request.setInteractiveAuthorizationAllowed(true);
    auto *watcher = new QDBusPendingCallWatcher(bus().asyncCall(request, noTimeout), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, what, callback, property, startsJob, generation = m_generation,
             owner = m_owner](QDBusPendingCallWatcher *finished) {
                finished->deleteLater();
                // Also on success: the service may have kept the old value.
                if (!property.isEmpty() && generation == m_generation) {
                    m_values->announce(property);
                }
                if (finished->isError()) {
                    const QDBusError error = finished->error();
                    if (!callback.isCallable()) {
                        qmlWarning(this) << what << " failed: " << error.name() << ": " << error.message();
                    }
                    finish(what, callback, {makeError(DBusValues::shortErrorName(error.name()), error.message())});
                    return;
                }
                const QVariantList results = DBusValues::toPlain(finished->reply().arguments()).toList();
                // The job may not be in `Jobs` yet, and not every service has that.
                // Not if the service that answered has left the bus since. A
                // service that this call started had no owner before.
                takeOwner();
                if (startsJob && generation == m_generation && !m_owner.isEmpty() &&
                    (owner.isEmpty() || owner == m_owner)) {
                    const QString job = results.value(0).toString();
                    m_jobs.insert(job, jobState(job).value_or(JobState()));
                }
                QJSValue result;
                if (QJSEngine *engine = qjsEngine(this); engine && !results.isEmpty()) {
                    result = DBusValues::toScript(*engine, results.size() == 1 ? results.first() : QVariant(results));
                }
                finish(what, callback, {QJSValue(QJSValue::NullValue), result});
            });
}

// A mistake in the calling program. The callback runs later, as it always does.
void NexusService::fail(const QString &what, const QString &text, const QJSValue &callback)
{
    qmlWarning(this) << what << ": " << text;
    if (callback.isCallable()) {
        QMetaObject::invokeMethod(
            this,
            [this, what, text, callback] {
                finish(what, callback, {makeError(QStringLiteral("InvalidArgument"), text)});
            },
            Qt::QueuedConnection);
    }
}

void NexusService::finish(const QString &what, const QJSValue &callback, const QJSValueList &arguments)
{
    if (!callback.isCallable()) {
        return;
    }
    const QJSValue outcome = callback.call(arguments);
    if (outcome.isError()) {
        qmlWarning(this) << "The callback of " << what << " failed: " << outcome.toString() << '\n'
                         << outcome.property(QStringLiteral("stack")).toString();
    }
}

QJSValue NexusService::makeError(const QString &name, const QString &text) const
{
    QJSEngine *engine = qjsEngine(this);
    if (!engine) {
        return {};
    }
    QJSValue error = engine->newObject();
    error.setProperty(QStringLiteral("name"), name);
    error.setProperty(QStringLiteral("message"), text);
    return error;
}
