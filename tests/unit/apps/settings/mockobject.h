#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QHash>
#include <QVariantMap>

/// D-Bus objects with properties below one path, such as those of systemd and
/// KWin. Records method calls and changed properties.
class MockObject : public QDBusVirtualObject
{
    Q_OBJECT

public:
    struct Call {
        QString method;
        QVariantList arguments;
    };

    MockObject(const QDBusConnection &bus, const QString &service, const QString &path)
        : m_bus(bus)
        , m_service(service)
        , m_path(path)
    {
        m_bus.registerVirtualObject(path, this, QDBusConnection::SubPath);
        m_bus.registerService(service);
    }
    ~MockObject() override
    {
        m_bus.unregisterService(m_service);
        m_bus.unregisterObject(m_path, QDBusConnection::UnregisterTree);
    }
    Q_DISABLE_COPY_MOVE(MockObject)

    /// By path and then by property name.
    QHash<QString, QVariantMap> properties;
    /// Results of methods. A method without one returns nothing.
    QHash<QString, QVariant> results;
    /// D-Bus error name of the next method call, or empty.
    QString nextError;
    QList<Call> calls;

    void change(const QString &path, const QString &interface, const QVariantMap &changed)
    {
        properties[path].insert(changed);
        QDBusMessage signal = QDBusMessage::createSignal(path, QStringLiteral("org.freedesktop.DBus.Properties"),
                                                         QStringLiteral("PropertiesChanged"));
        signal << interface << changed << QStringList();
        m_bus.send(signal);
    }

    [[nodiscard]] QString introspect(const QString & /*path*/) const override { return {}; }

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &bus) override
    {
        const QVariantList arguments = message.arguments();
        if (message.interface() == QLatin1StringView("org.freedesktop.DBus.Properties")) {
            QVariantMap &values = properties[message.path()];
            if (message.member() == QLatin1StringView("GetAll")) {
                return bus.send(message.createReply(QVariant(values)));
            }
            const QString name = arguments.value(1).toString();
            if (message.member() == QLatin1StringView("Get")) {
                return bus.send(message.createReply(QVariant::fromValue(QDBusVariant(values.value(name)))));
            }
            const QVariant value = arguments.value(2).value<QDBusVariant>().variant();
            calls.append({name, {message.path(), value}});
            // Refuses another type, as a real object does.
            if (value.metaType() != values.value(name).metaType()) {
                return bus.send(message.createErrorReply(QDBusError::InvalidSignature, QStringLiteral("wrong type")));
            }
            values.insert(name, value);
            return bus.send(message.createReply());
        }
        calls.append({message.member(), arguments});
        if (!nextError.isEmpty()) {
            return bus.send(message.createErrorReply(std::exchange(nextError, {}), QStringLiteral("refused")));
        }
        if (results.contains(message.member())) {
            return bus.send(message.createReply(results.value(message.member())));
        }
        return bus.send(message.createReply());
    }

private:
    QDBusConnection m_bus;
    QString m_service;
    QString m_path;
};
