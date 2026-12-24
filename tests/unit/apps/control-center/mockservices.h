#pragma once

#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QObject>
#include <QVariantMap>

using MockList = QList<QVariantMap>;
Q_DECLARE_METATYPE(MockList)

/// Base of the stand-ins for the NEXUS services, with the types of the D-Bus
/// contract. The next call fails when `nextError` is set.
class MockService : public QObject, protected QDBusContext
{
    Q_OBJECT

public:
    MockService(QDBusConnection connection, QString path, QString interface)
        : m_connection(std::move(connection))
        , m_path(std::move(path))
        , m_interface(std::move(interface))
    {
        qDBusRegisterMetaType<MockList>();
    }

    QString nextError;

protected:
    bool fail()
    {
        if (nextError.isEmpty()) {
            return false;
        }
        sendErrorReply(QStringLiteral("io.github.davidgelmann.Nexus1.Error.") + std::exchange(nextError, {}),
                       QStringLiteral("The mock says no."));
        return true;
    }

    void announce(const QString &property, const QVariant &value)
    {
        QDBusMessage message = QDBusMessage::createSignal(m_path, QStringLiteral("org.freedesktop.DBus.Properties"),
                                                          QStringLiteral("PropertiesChanged"));
        message << m_interface << QVariantMap{{property, value}} << QStringList();
        m_connection.send(message);
    }

private:
    QDBusConnection m_connection;
    QString m_path;
    QString m_interface;
};

class MockHardware : public MockService
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.davidgelmann.Nexus1.Hardware")
    Q_PROPERTY(QVariantMap Summary MEMBER summary)
    Q_PROPERTY(MockList Devices MEMBER devices)

public:
    using MockService::MockService;

    QVariantMap summary;
    MockList devices;
    MockList drivers;
    int refreshes = 0;
    /// The signals leave before the reply does.
    bool finishEarly = false;
    /// The last job. Every job has a name of its own.
    QString job;
    int jobs = 0;
    /// Error name for JobFinished, or empty for success.
    QString jobError;

    void finish()
    {
        for (QVariantMap &driver : drivers) {
            driver[QStringLiteral("installed")] = driver[QStringLiteral("installed")].toBool() || jobError.isEmpty();
        }
        Q_EMIT JobFinished(job, jobError.isEmpty(), jobError,
                           jobError.isEmpty() ? QString() : QStringLiteral("details"));
    }

public Q_SLOTS:
    void Refresh() { ++refreshes; }
    MockList ListDrivers() { return fail() ? MockList() : drivers; }
    QString InstallDriver(const QString & /*package*/)
    {
        if (fail()) {
            return {};
        }
        job = QStringLiteral("job%1").arg(++jobs);
        if (finishEarly) {
            finish();
        } else {
            Q_EMIT JobProgress(QStringLiteral("other"), 0.9, QStringLiteral("Not ours"));
            QMetaObject::invokeMethod(
                this,
                [this] { Q_EMIT JobProgress(job, 0.4, QStringLiteral("Downloading packages")); },
                Qt::QueuedConnection);
        }
        return job;
    }

Q_SIGNALS:
    void JobProgress(const QString &job, double fraction, const QString &stage);
    void JobFinished(const QString &job, bool success, const QString &error, const QString &message);
};

class MockUpdates : public MockService
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.davidgelmann.Nexus1.Updates")
    Q_PROPERTY(bool Available MEMBER available)
    Q_PROPERTY(MockList Updates MEMBER updates)
    Q_PROPERTY(bool RebootRequired MEMBER rebootRequired)

public:
    using MockService::MockService;

    bool available = true;
    MockList updates;
    bool rebootRequired = false;
};

class MockRecovery : public MockService
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.davidgelmann.NexusRecovery1")
    Q_PROPERTY(bool Supported MEMBER supported)
    Q_PROPERTY(QString UnsupportedReason MEMBER reason)
    Q_PROPERTY(MockList Snapshots MEMBER snapshots)
    Q_PROPERTY(QString PendingRestore MEMBER pending)
    Q_PROPERTY(QString BootedSnapshot MEMBER booted)

public:
    using MockService::MockService;

    bool supported = true;
    QString reason;
    MockList snapshots;
    QString pending;
    QString booted;

    void setSupported(bool value, const QString &why)
    {
        supported = value;
        reason = why;
        announce(QStringLiteral("UnsupportedReason"), reason);
        announce(QStringLiteral("Supported"), supported);
    }

    static QVariantMap snapshot(const QString &id, const QString &kind, const QString &description, qint64 created)
    {
        return {{QStringLiteral("id"), id},
                {QStringLiteral("kind"), kind},
                {QStringLiteral("description"), description},
                {QStringLiteral("created"), created}};
    }

public Q_SLOTS:
    QString CreateSnapshot(const QString &description)
    {
        if (fail()) {
            return {};
        }
        constexpr qint64 now = 1790000000;
        snapshots.prepend(snapshot(QStringLiteral("new"), QStringLiteral("manual"), description, now));
        announceSnapshots();
        return QStringLiteral("new");
    }

    void DeleteSnapshot(const QString &id)
    {
        if (!fail()) {
            snapshots.removeIf([&](const QVariantMap &entry) { return entry[QStringLiteral("id")] == id; });
            announceSnapshots();
        }
    }

    void RestoreSnapshot(const QString &id)
    {
        if (!fail()) {
            setPending(id);
        }
    }

    void CancelRestore()
    {
        if (!fail()) {
            setPending({});
        }
    }

private:
    void setPending(const QString &id)
    {
        pending = id;
        announce(QStringLiteral("PendingRestore"), pending);
    }

    void announceSnapshots() { announce(QStringLiteral("Snapshots"), QVariant::fromValue(snapshots)); }
};
