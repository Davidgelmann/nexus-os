#pragma once

#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QMap>
#include <QMutex>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>
#include <QVariantMap>

#include <functional>

using Dictionaries = QList<QVariantMap>;

/// A session bus of its own. Create it before the application object, because
/// Qt connects to the session bus only once.
class PrivateBus
{
public:
    PrivateBus()
    {
        m_daemon.setWorkingDirectory(m_directory.path());
        m_daemon.start(QStringLiteral("dbus-daemon"),
                       {QStringLiteral("--session"), QStringLiteral("--print-address"), QStringLiteral("--nofork")});
        if (m_daemon.waitForStarted() && m_daemon.waitForReadyRead()) {
            m_address = QString::fromUtf8(m_daemon.readLine()).trimmed();
        }
        qputenv("DBUS_SESSION_BUS_ADDRESS", m_address.toUtf8());
    }
    ~PrivateBus()
    {
        m_daemon.terminate();
        m_daemon.waitForFinished();
    }
    Q_DISABLE_COPY_MOVE(PrivateBus)
    [[nodiscard]] QString address() const { return m_address; }

private:
    QTemporaryDir m_directory;
    QProcess m_daemon;
    QString m_address;
};

/// The NEXUS services with the types of the D-Bus contract. It answers in a
/// thread of its own, because the client may wait for introspection data.
class MockServices : public QDBusVirtualObject
{
    Q_OBJECT

public:
    struct Call {
        QString service;
        QString method;
        QVariantList arguments;
        QString signature;
    };

    explicit MockServices(const QString &busAddress)
        : m_bus(QDBusConnection::connectToBus(busAddress, QStringLiteral("mock")))
    {
        qDBusRegisterMetaType<Dictionaries>();
        m_bus.registerVirtualObject(QStringLiteral("/io/github/davidgelmann/Nexus1"), this, QDBusConnection::SubPath);
        moveToThread(&m_thread);
        m_thread.start();
    }
    ~MockServices() override
    {
        stop();
        m_bus.unregisterObject(QStringLiteral("/io/github/davidgelmann/Nexus1"));
        m_thread.quit();
        m_thread.wait();
        QDBusConnection::disconnectFromBus(QStringLiteral("mock"));
    }
    Q_DISABLE_COPY_MOVE(MockServices)

    bool start() { return m_bus.registerService(name()); }
    bool stop() { return m_bus.unregisterService(name()); }

    /// Replaces all properties without telling anyone. Use before start().
    void load(const QString &service, const QVariantMap &properties)
    {
        const QMutexLocker lock(&m_mutex);
        m_properties[service] = properties;
    }
    /// Changes one property and announces it.
    void change(const QString &service, const QString &property, const QVariant &value)
    {
        {
            const QMutexLocker lock(&m_mutex);
            m_properties[service][property] = value;
        }
        announce(service, property, value);
    }
    void emitSignal(const QString &service, const QString &signal, const QVariantList &arguments)
    {
        QDBusMessage message = QDBusMessage::createSignal(path(service), name() + u'.' + service, signal);
        message.setArguments(arguments);
        m_bus.send(message);
    }

    /// The next calls of this method, or writes of this property, fail. An
    /// empty error lets them work again.
    void failWith(const QString &operation, const QString &error, const QString &text = {})
    {
        const QMutexLocker lock(&m_mutex);
        m_errors[operation] = {error, text};
    }
    /// Calls of this method get no reply until release().
    void hold(const QString &method)
    {
        const QMutexLocker lock(&m_mutex);
        m_held.insert(method, {});
    }
    void release(const QString &method)
    {
        QList<QDBusMessage> waiting;
        {
            const QMutexLocker lock(&m_mutex);
            waiting = m_held.take(method);
        }
        for (const QDBusMessage &message : waiting) {
            m_bus.send(replyTo(message));
        }
    }

    /// Calls and property writes ("Set") so far, without reads.
    [[nodiscard]] QList<Call> calls(const QString &method) const
    {
        const QMutexLocker lock(&m_mutex);
        QList<Call> result;
        for (const Call &call : m_calls) {
            if (call.method == method) {
                result.append(call);
            }
        }
        return result;
    }
    void clearCalls()
    {
        const QMutexLocker lock(&m_mutex);
        m_calls.clear();
    }

    [[nodiscard]] QString introspect(const QString &objectPath) const override
    {
        const QString service = objectPath.section(u'/', -1);
        QString methods;
        const auto entries = signatures().value(service);
        for (auto it = entries.cbegin(); it != entries.cend(); ++it) {
            methods += QStringLiteral("<method name=\"%1\">").arg(it.key());
            for (const QChar type : it.value()) {
                methods += QStringLiteral("<arg type=\"%1\" direction=\"in\"/>").arg(type);
            }
            methods += QStringLiteral("</method>");
        }
        return QStringLiteral("<interface name=\"%1.%2\">%3</interface>").arg(name(), service, methods);
    }

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
    {
        const QString service = message.path().section(u'/', -1);
        if (message.interface() == QLatin1String("org.freedesktop.DBus.Properties")) {
            if (message.member() == QLatin1String("GetAll")) {
                const QMutexLocker lock(&m_mutex);
                return connection.send(message.createReply(QVariant(m_properties.value(service))));
            }
            if (message.member() == QLatin1String("Set")) {
                return connection.send(write(service, message));
            }
            return false;
        }
        const auto methods = signatures().value(service);
        if (!methods.contains(message.member())) {
            return false;
        }
        {
            const QMutexLocker lock(&m_mutex);
            m_calls.append({service, message.member(), message.arguments(), message.signature()});
            if (const auto held = m_held.find(message.member()); held != m_held.end()) {
                held->append(message);
                return true;
            }
        }
        return connection.send(replyTo(message));
    }

private:
    struct Failure {
        QString error;
        QString text;
    };

    static QString name() { return QStringLiteral("io.github.davidgelmann.Nexus1"); }
    static QString path(const QString &service) { return QStringLiteral("/io/github/davidgelmann/Nexus1/") + service; }

    /// Input types of every method, from build/contract/system/interfaces.
    static QMap<QString, QMap<QString, QString>> signatures()
    {
        const auto text = [](const char *value) { return QString::fromLatin1(value); };
        return {
            {text("Network"),
             {{text("ScanWifi"), {}},
              {text("ConnectWifi"), text("ssb")},
              {text("ActivateConnection"), text("s")},
              {text("DeactivateConnection"), text("s")},
              {text("ForgetConnection"), text("s")},
              {text("SetAutoconnect"), text("sb")}}},
            {text("Bluetooth"),
             {{text("StartDiscovery"), {}},
              {text("StopDiscovery"), {}},
              {text("Pair"), text("s")},
              {text("CancelPairing"), text("s")},
              {text("Connect"), text("s")},
              {text("Disconnect"), text("s")},
              {text("Remove"), text("s")},
              {text("AnswerPairing"), text("sbs")}}},
            {text("Audio"),
             {{text("SetDefault"), text("ss")},
              {text("SetVolume"), text("sud")},
              {text("SetMuted"), text("sub")},
              {text("MoveStream"), text("sus")}}},
            {text("Power"), {{text("Perform"), text("s")}}},
        };
    }

    QDBusMessage replyTo(const QDBusMessage &message) const
    {
        const QMutexLocker lock(&m_mutex);
        const Failure failure = m_errors.value(message.member());
        if (!failure.error.isEmpty()) {
            return message.createErrorReply(name() + QStringLiteral(".Error.") + failure.error, failure.text);
        }
        // Like the real service, which refuses arguments of other types.
        const QString wanted = signatures().value(message.path().section(u'/', -1)).value(message.member());
        if (message.signature() != wanted) {
            return message.createErrorReply(QDBusError::InvalidSignature, message.signature());
        }
        return message.createReply();
    }

    QDBusMessage write(const QString &service, const QDBusMessage &message)
    {
        const QString property = message.arguments().value(1).toString();
        const QVariant value = message.arguments().value(2).value<QDBusVariant>().variant();
        {
            const QMutexLocker lock(&m_mutex);
            m_calls.append({service, QStringLiteral("Set"), {property, value}, QString::fromLatin1(value.typeName())});
            const Failure failure = m_errors.value(property);
            if (!failure.error.isEmpty()) {
                return message.createErrorReply(name() + QStringLiteral(".Error.") + failure.error, failure.text);
            }
            QVariant &current = m_properties[service][property];
            if (current.metaType() != value.metaType()) {
                return message.createErrorReply(QDBusError::InvalidSignature, QString::fromLatin1(value.typeName()));
            }
            current = value;
        }
        announce(service, property, value);
        return message.createReply();
    }

    void announce(const QString &service, const QString &property, const QVariant &value)
    {
        QDBusMessage message = QDBusMessage::createSignal(
            path(service), QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"));
        message << QString(name() + u'.' + service) << QVariantMap{{property, value}} << QStringList();
        m_bus.send(message);
    }

    QDBusConnection m_bus;
    QThread m_thread;
    mutable QMutex m_mutex;
    QMap<QString, QVariantMap> m_properties;
    QMap<QString, Failure> m_errors;
    QMap<QString, QList<QDBusMessage>> m_held;
    QList<Call> m_calls;
};
