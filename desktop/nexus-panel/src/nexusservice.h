#pragma once

#include <QDBusServiceWatcher>
#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>

/// TO BE REPLACED by the type of the same name in the module Nexus.System,
/// which the system services deliver. The two have the same interface. When it
/// is there, delete this class and add `import Nexus.System` to the QML files
/// that use NexusService.
///
/// One object of the session service `io.github.davidgelmann.Nexus1`. See
/// system/interfaces in the repository for the properties and methods.
///
///     NexusService { id: network; service: "Network" }
///     visible: network.ready && network.values.WifiAvailable
///     onClicked: network.set("WifiEnabled", false)
class NexusService : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    /// Name of the object and the interface, for example "Network".
    Q_PROPERTY(QString service READ service WRITE setService NOTIFY serviceChanged REQUIRED)
    /// The service runs and its properties are known.
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
    /// All properties by name. Empty while not ready.
    Q_PROPERTY(QVariantMap values READ values NOTIFY valuesChanged)

public:
    explicit NexusService(QObject *parent = nullptr);

    [[nodiscard]] QString service() const { return m_service; }
    void setService(const QString &service);
    [[nodiscard]] bool ready() const { return m_ready; }
    [[nodiscard]] QVariantMap values() const { return m_values; }

    /// Changes a property. `values` follows when the service confirms it. Calls
    /// that come faster than the service answers are reduced to the last one.
    Q_INVOKABLE void set(const QString &property, const QVariant &value);
    /// Calls a method. `callback` is optional and gets the first return value
    /// and the error name, which is empty on success.
    Q_INVOKABLE void call(const QString &method, const QVariantList &arguments = {}, const QJSValue &callback = {});

    static QString busName();
    static QString pathOf(const QString &service);
    static QString interfaceOf(const QString &service);

Q_SIGNALS:
    void serviceChanged();
    void readyChanged();
    void valuesChanged();
    /// A change or call failed. The message is English and meant for logs.
    void failed(const QString &operation, const QString &error, const QString &message);

private Q_SLOTS:
    void applyChanges(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void fetch();
    void reset();
    void sendSet(const QString &property, const QVariant &value);

    QString m_service;
    bool m_ready = false;
    QVariantMap m_values;
    // Properties with a running Set call, and the value that comes next.
    QHash<QString, QVariant> m_pending;
    QDBusServiceWatcher m_watcher;
};
