#pragma once

#include <QDBusContext>
#include <QDBusServiceWatcher>
#include <QObject>
#include <QStringList>

/// The registry of tray items, `org.kde.StatusNotifierWatcher`. Applications
/// register there and hosts such as the panel ask it for the list.
///
/// In a Plasma session another process may already own the name. This one then
/// waits in the bus's queue and takes over when the other one ends.
class StatusNotifierWatcher : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierWatcher")

    Q_PROPERTY(QStringList RegisteredStatusNotifierItems READ items)
    Q_PROPERTY(bool IsStatusNotifierHostRegistered READ hasHost)
    Q_PROPERTY(int ProtocolVersion READ protocolVersion)

public:
    explicit StatusNotifierWatcher(QObject *parent = nullptr);

    static QString serviceName();
    static QString objectPath();

    /// Items as "SERVICE/OBJECT/PATH".
    [[nodiscard]] QStringList items() const { return m_items; }
    [[nodiscard]] bool hasHost() const { return !m_hosts.isEmpty(); }
    [[nodiscard]] static int protocolVersion() { return 0; }

    /// Applications pass a bus name, or an object path on their own connection.
    /// Returns an empty text if it is neither.
    static QString itemAddress(const QString &argument, const QString &sender);

public Q_SLOTS:
    Q_SCRIPTABLE void RegisterStatusNotifierItem(const QString &service);
    Q_SCRIPTABLE void RegisterStatusNotifierHost(const QString &service);

Q_SIGNALS:
    Q_SCRIPTABLE void StatusNotifierItemRegistered(const QString &item);
    Q_SCRIPTABLE void StatusNotifierItemUnregistered(const QString &item);
    Q_SCRIPTABLE void StatusNotifierHostRegistered();
    Q_SCRIPTABLE void StatusNotifierHostUnregistered();

private:
    void removeService(const QString &service);

    QStringList m_items;
    QStringList m_hosts;
    QDBusServiceWatcher m_serviceWatcher;
};
