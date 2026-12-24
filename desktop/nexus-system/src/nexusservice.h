#pragma once

#include "interfacedescription.h"

#include <QDBusMessage>
#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QVariant>

class QDBusConnection;
class QDBusPendingCall;
class QDBusPendingCallWatcher;
class ServiceValues;

/// One NEXUS service, for example `NexusService { service: "Network" }`.
/// Nothing here waits for the service.
class NexusService : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    /// Hardware, Power, Network, Bluetooth, Audio, Updates, Flatpak or Recovery.
    Q_PROPERTY(QString service READ service WRITE setService NOTIFY serviceChanged)
    /// The service runs and `values` holds its state.
    Q_PROPERTY(bool ready READ isReady NOTIFY readyChanged)
    /// One entry for each D-Bus property. Entries hold empty values while the
    /// service is not ready. A QVariant, because the names are only known at run
    /// time and qmllint would report each of them.
    Q_PROPERTY(QVariant values READ values NOTIFY valuesChanged)

public:
    /// What the signals told about a job so far.
    struct JobState {
        double fraction = -1;
        QString stage;
        bool finished = false;
        bool success = false;
        QString error;
        QString message;
    };

    explicit NexusService(QObject *parent = nullptr);

    [[nodiscard]] QString service() const { return m_service; }
    void setService(const QString &service);
    [[nodiscard]] bool isReady() const { return m_ready; }
    [[nodiscard]] QVariant values() const;
    [[nodiscard]] JobState jobState(const QString &job) const;

    /// Changes a property. `callback(error)` is optional.
    Q_INVOKABLE void set(const QString &name, const QJSValue &value, const QJSValue &callback = QJSValue());
    /// Calls a method. `args` is an array. `callback(error, result)` is optional.
    /// `error` is null or has `name` and `message`. `result` is undefined, the
    /// value, or an array if the method returns several values.
    Q_INVOKABLE void call(const QString &method, const QJSValue &args = QJSValue(),
                          const QJSValue &callback = QJSValue());

Q_SIGNALS:
    void serviceChanged();
    void readyChanged();
    void valuesChanged();
    /// A D-Bus signal of the service arrived. `args` is an array.
    void notified(const QString &name, const QJSValue &args);
    /// The service left the bus. Its jobs are gone.
    void lost();

private Q_SLOTS:
    void onNameOwnerChanged(const QDBusMessage &message);
    void onPropertiesChanged(const QDBusMessage &message);
    void onSignal(const QDBusMessage &message);

private:
    [[nodiscard]] QDBusConnection bus() const;
    void subscribe(bool enable);
    void setOwner(const QString &owner);
    void load();
    void onLoaded(QDBusPendingCallWatcher *watcher);
    void apply(const QVariantMap &values);
    void setReady(bool ready);
    void resetValues();
    void recordJob(const QString &name, const QVariantList &args);
    void send(const QDBusMessage &message, const QString &what, const QJSValue &callback,
              const QString &property = QString());
    void fail(const QString &what, const QString &text, const QJSValue &callback);
    void finish(const QString &what, const QJSValue &callback, const QJSValueList &arguments);
    [[nodiscard]] QJSValue makeError(const QString &name, const QString &text) const;

    QString m_service;
    InterfaceDescription m_description;
    ServiceValues *m_values = nullptr;
    // Unique bus name of the running service, empty while it does not run.
    QString m_owner;
    bool m_ready = false;
    QDBusPendingCallWatcher *m_ownerQuery = nullptr;
    QDBusPendingCallWatcher *m_loading = nullptr;
    // Kept because signals can arrive before the reply that names the job.
    QHash<QString, JobState> m_jobs;
    QStringList m_finishedJobs;
};
