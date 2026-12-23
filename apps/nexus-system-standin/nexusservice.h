#pragma once

#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QJSValue>
#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>

/// One object of the NEXUS system services. `service` is "Power", "Updates" and
/// so on, or "Recovery", which is on the system bus.
class NexusService : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString service READ service WRITE setService NOTIFY serviceChanged REQUIRED)
    /// All properties by their D-Bus names. Lists of dictionaries are arrays of objects.
    Q_PROPERTY(QVariantMap values READ values NOTIFY valuesChanged)
    /// The values are there. False while the service does not answer.
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)

public:
    explicit NexusService(QObject *parent = nullptr);
    [[nodiscard]] QString service() const { return m_service; }
    void setService(const QString &service);
    [[nodiscard]] QVariantMap values() const { return m_values; }
    [[nodiscard]] bool ready() const { return m_ready; }

    /// Writes a property. A failure is reported by `failed`.
    Q_INVOKABLE void set(const QString &property, const QVariant &value);
    /// Calls a method. `callback(result, error)`: result is the first return
    /// value or undefined. error is null, or { name, message } where name is
    /// the last part of the D-Bus error name, for example "NotAuthorized".
    Q_INVOKABLE void call(const QString &method, const QVariantList &arguments = {}, const QJSValue &callback = {});

Q_SIGNALS:
    void serviceChanged();
    void valuesChanged();
    void readyChanged();
    /// A D-Bus signal other than PropertiesChanged, for example "JobFinished".
    void signalReceived(const QString &name, const QVariantList &arguments);
    /// set(), or call() without a callback, did not work.
    void failed(const QString &operation, const QString &name, const QString &message);

private Q_SLOTS:
    void onMessage(const QDBusMessage &message);
    void onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void fetch();
    void setReady(bool ready);
    [[nodiscard]] QDBusConnection bus() const;

    QString m_service, m_name, m_path, m_interface;
    QVariantMap m_values;
    bool m_ready = false;
    QDBusServiceWatcher m_watcher;
};
