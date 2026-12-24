#pragma once

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QThread>

/// A bus of its own that stands for both the session and the system bus. Make
/// it before anything uses D-Bus.
class PrivateBus
{
public:
    PrivateBus()
    {
        m_daemon.start(QStringLiteral("dbus-daemon"),
                       {QStringLiteral("--session"), QStringLiteral("--print-address"), QStringLiteral("--nofork")});
        if (m_daemon.waitForReadyRead()) {
            m_address = QString::fromUtf8(m_daemon.readLine()).trimmed();
            qputenv("DBUS_SESSION_BUS_ADDRESS", m_address.toUtf8());
            qputenv("DBUS_SYSTEM_BUS_ADDRESS", m_address.toUtf8());
        }
        m_thread.start();
    }

    ~PrivateBus() { stop(); }

    /// Ends the services. Call it before a mock is destroyed.
    void stop()
    {
        // No call may reach a mock any more when it is destroyed.
        for (const QString &name : std::as_const(m_connections)) {
            QDBusConnection::disconnectFromBus(name);
        }
        for (QObject *object : std::as_const(m_objects)) {
            QMetaObject::invokeMethod(
                object, [object] { object->moveToThread(QCoreApplication::instance()->thread()); },
                Qt::BlockingQueuedConnection);
        }
        m_connections.clear();
        m_objects.clear();
        m_thread.quit();
        m_thread.wait();
        m_daemon.kill();
        m_daemon.waitForFinished();
    }

    Q_DISABLE_COPY_MOVE(PrivateBus)

    [[nodiscard]] bool isValid() const { return !m_address.isEmpty(); }

    /// A connection of its own for a mock service.
    [[nodiscard]] QDBusConnection connection(const QString &name)
    {
        m_connections.append(name);
        return QDBusConnection::connectToBus(m_address, name);
    }

    /// Lets the object answer from another thread, as a real service does. A
    /// client that waits for an answer would block it otherwise.
    bool publish(QDBusConnection connection, const QString &path, QObject *object)
    {
        // Moved last, because the registration adds a child to the object.
        const bool registered = connection.registerObject(
            path, object,
            QDBusConnection::ExportAllProperties | QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals);
        object->moveToThread(&m_thread);
        m_objects.append(object);
        return registered;
    }

private:
    QProcess m_daemon;
    QString m_address;
    QStringList m_connections;
    QList<QObject *> m_objects;
    QThread m_thread;
};
