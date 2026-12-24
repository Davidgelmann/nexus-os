#pragma once

#include <QDBusConnection>
#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>

#include <functional>

class QDBusMessage;

/// One interface of a systemd service that starts on demand, such as
/// org.freedesktop.timedate1. Reads its properties, follows changes and calls
/// its methods with the polkit password dialog allowed.
class SystemService : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS

    /// The properties are there.
    Q_PROPERTY(bool ready READ ready NOTIFY stateChanged)
    /// The service was asked and did not answer.
    Q_PROPERTY(bool unavailable READ unavailable NOTIFY stateChanged)
    /// A change is being made, or waits for the user's password.
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)

public:
    [[nodiscard]] bool ready() const { return m_ready; }
    [[nodiscard]] bool unavailable() const { return m_unavailable; }
    [[nodiscard]] bool busy() const { return m_pending > 0; }

Q_SIGNALS:
    void stateChanged();
    void valuesChanged();
    /// A change did not work. The message can be shown to the user.
    void failed(const QString &message);

protected:
    struct Address {
        QString name;
        QString path;
    };
    /// The interface has the same name as the service.
    SystemService(const QDBusConnection &bus, Address address, QObject *parent);

    [[nodiscard]] QVariant value(const QString &property) const { return m_values.value(property); }
    /// Calls a method that changes something, then reads the properties again.
    void change(const QString &method, const QVariantList &arguments);
    void call(const QString &method, const QVariantList &arguments,
              const std::function<void(const QDBusMessage &)> &finished);

private Q_SLOTS:
    void onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void fetch();

    QDBusConnection m_bus;
    Address m_address;
    QVariantMap m_values;
    bool m_ready = false;
    bool m_unavailable = false;
    int m_pending = 0;
};
