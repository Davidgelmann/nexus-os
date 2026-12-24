// A stand-in for the NEXUS services with just enough behaviour for the tests.
// The interface io.github.davidgelmann.Mock on the path /mock controls it.
#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusVariant>
#include <QDBusVirtualObject>

#include <cstdlib>
#include <utility>

namespace
{
using MapList = QList<QVariantMap>;

const QString prefix = QStringLiteral("io.github.davidgelmann.");
const QString propertiesInterface = QStringLiteral("org.freedesktop.DBus.Properties");

QString pathOf(const QString &interface)
{
    return u'/' + QString(interface).replace(u'.', u'/');
}

QString signatureOf(const QVariant &value)
{
    if (value.metaType() == QMetaType::fromType<QDBusArgument>()) {
        return value.value<QDBusArgument>().currentSignature();
    }
    return QString::fromLatin1(QDBusMetaType::typeToSignature(value.metaType()));
}

class MockService : public QDBusVirtualObject
{
    Q_OBJECT

public:
    MockService()
    {
        const QVariantMap home = {{QStringLiteral("ssid"), QStringLiteral("Home")},
                                  {QStringLiteral("strength"), QVariant::fromValue<uchar>(70)},
                                  {QStringLiteral("frequency"), QVariant::fromValue<uint>(5180)},
                                  {QStringLiteral("active"), true}};
        const QVariantMap wired = {
            {QStringLiteral("name"), QStringLiteral("eth0")},
            {QStringLiteral("addresses"), QStringList{QStringLiteral("10.0.0.2"), QStringLiteral("fe80::1")}},
            // Deeper than the contract goes today.
            {QStringLiteral("nested"),
             QVariant::fromValue(QDBusVariant(QVariant::fromValue(MapList{{{QStringLiteral("deep"), 1}}})))}};
        m_properties[prefix + QStringLiteral("Nexus1.Network")] = {
            {QStringLiteral("Available"), true},
            {QStringLiteral("State"), QStringLiteral("connected")},
            {QStringLiteral("PrimaryStrength"), QVariant::fromValue<uchar>(70)},
            {QStringLiteral("WifiEnabled"), true},
            {QStringLiteral("NetworkingEnabled"), true},
            {QStringLiteral("AccessPoints"), QVariant::fromValue(MapList{home})},
            {QStringLiteral("Devices"), QVariant::fromValue(MapList{wired})},
            {QStringLiteral("NotInTheContract"), 1}};
        m_properties[prefix + QStringLiteral("Nexus1.Hardware")] = {
            {QStringLiteral("Summary"), QVariantMap{{QStringLiteral("hostname"), QStringLiteral("nexus")},
                                                    {QStringLiteral("memoryBytes"), Q_UINT64_C(68719476736)}}}};
        m_properties[prefix + QStringLiteral("Nexus1.Power")] = {
            {QStringLiteral("SecondsToEmpty"), Q_INT64_C(5000000000)},
            {QStringLiteral("Profiles"), QStringList{QStringLiteral("balanced"), QStringLiteral("performance")}},
            {QStringLiteral("Profile"), QStringLiteral("balanced")},
            {QStringLiteral("Brightness"), 0.5}};
        m_properties[prefix + QStringLiteral("Nexus1.Updates")] = {
            {QStringLiteral("Available"), true},
            {QStringLiteral("Jobs"),
             QVariant::fromValue(MapList{{{QStringLiteral("id"), QStringLiteral("old")},
                                          {QStringLiteral("fraction"), 0.25},
                                          {QStringLiteral("stage"), QStringLiteral("Early")}}})}};
        m_properties[prefix + QStringLiteral("NexusRecovery1")] = {{QStringLiteral("Supported"), true}};
    }

    [[nodiscard]] QString introspect(const QString & /*path*/) const override { return {}; }

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
    {
        const QVariantList arguments = message.arguments();
        const QString member = message.member();
        if (message.interface() == propertiesInterface) {
            return handleProperties(message, connection);
        }
        if (message.interface() == prefix + QStringLiteral("Mock")) {
            return control(message, connection);
        }

        QString signature;
        for (const QVariant &argument : arguments) {
            signature += signatureOf(argument);
        }
        m_lastCall = member + u'(' + signature + u')';
        m_interactive = message.isInteractiveAuthorizationAllowed();

        if (member == u"ConnectWifi" && arguments.value(0).toString() == u"slow") {
            message.setDelayedReply(true);
            m_waiting = message;
            return true;
        }
        if (member == u"ActivateConnection") {
            return connection.send(message.createErrorReply(
                prefix + QStringLiteral("Nexus1.Error.") + arguments.value(0).toString(), QStringLiteral("As asked")));
        }
        if (member == u"Check") {
            // The whole job passes before the reply that names it.
            progress(connection, QStringLiteral("quick"), 0.5, QStringLiteral("Reading"));
            jobFinished(connection, QStringLiteral("quick"), true, QString());
            return connection.send(message.createReply(QStringLiteral("quick")));
        }
        if (member == u"Install" || member == u"InstallDriver") {
            return connection.send(message.createReply(QStringLiteral("long")));
        }
        if (member == u"Search") {
            return connection.send(message.createReply(QVariant::fromValue(
                MapList{{{QStringLiteral("id"), arguments.value(0)}, {QStringLiteral("installed"), false}}})));
        }
        return connection.send(message.createReply());
    }

private:
    bool handleProperties(const QDBusMessage &message, const QDBusConnection &connection)
    {
        const QString interface = message.arguments().value(0).toString();
        if (message.member() == u"GetAll") {
            const QDBusMessage reply = message.createReply(m_properties.value(interface));
            if (m_holdNextLoad) {
                // Sent later, with the state of now.
                m_holdNextLoad = false;
                message.setDelayedReply(true);
                m_heldRequest = message;
                m_heldLoad = reply;
                return true;
            }
            return connection.send(reply);
        }
        const QString name = message.arguments().value(1).toString();
        const QVariant value = message.arguments().value(2).value<QDBusVariant>().variant();
        m_lastCall = name + u'=' + signatureOf(value);
        m_interactive = message.isInteractiveAuthorizationAllowed();
        if (name == u"NetworkingEnabled") {
            return connection.send(
                message.createErrorReply(prefix + QStringLiteral("Nexus1.Error.NotAuthorized"), QStringLiteral("No")));
        }
        // Accepted, but without effect.
        if (name != u"Profile") {
            change(connection, interface, name, value);
        }
        return connection.send(message.createReply());
    }

    void change(const QDBusConnection &connection, const QString &interface, const QString &name, const QVariant &value)
    {
        m_properties[interface][name] = value;
        QDBusMessage changed =
            QDBusMessage::createSignal(pathOf(interface), propertiesInterface, QStringLiteral("PropertiesChanged"));
        changed << interface << QVariantMap{{name, value}} << QStringList();
        connection.send(changed);
    }

    static void progress(const QDBusConnection &connection, const QString &job, double fraction, const QString &stage)
    {
        const QString interface = prefix + QStringLiteral("Nexus1.Updates");
        QDBusMessage message = QDBusMessage::createSignal(pathOf(interface), interface, QStringLiteral("JobProgress"));
        message << job << fraction << stage;
        connection.send(message);
    }

    static void jobFinished(const QDBusConnection &connection, const QString &job, bool success, const QString &error)
    {
        const QString interface = prefix + QStringLiteral("Nexus1.Updates");
        QDBusMessage message = QDBusMessage::createSignal(pathOf(interface), interface, QStringLiteral("JobFinished"));
        message << job << success << error << QStringLiteral("Text");
        connection.send(message);
    }

    bool control(const QDBusMessage &message, const QDBusConnection &connection)
    {
        const QVariantList arguments = message.arguments();
        const QString member = message.member();
        QVariantList result;
        if (member == u"LastCall") {
            result = {m_lastCall, m_interactive};
        } else if (member == u"Progress") {
            progress(connection, arguments.value(0).toString(), arguments.value(1).toDouble(),
                     arguments.value(2).toString());
        } else if (member == u"Finish") {
            const QString error = arguments.value(1).toString();
            jobFinished(connection, arguments.value(0).toString(), error.isEmpty(), error);
        } else if (member == u"Invalidate") {
            const QString interface = prefix + QStringLiteral("Nexus1.Network");
            m_properties[interface][QStringLiteral("State")] = QStringLiteral("asleep");
            QDBusMessage changed =
                QDBusMessage::createSignal(pathOf(interface), propertiesInterface, QStringLiteral("PropertiesChanged"));
            changed << interface << QVariantMap() << QStringList{QStringLiteral("State")};
            connection.send(changed);
        } else if (member == u"SetAccessPoints") {
            MapList points;
            const QStringList names = arguments.value(0).toStringList();
            for (const QString &name : names) {
                points.append({{QStringLiteral("ssid"), name}});
            }
            change(connection, prefix + QStringLiteral("Nexus1.Network"), QStringLiteral("AccessPoints"),
                   QVariant::fromValue(points));
        } else if (member == u"SetState") {
            change(connection, prefix + QStringLiteral("Nexus1.Network"), QStringLiteral("State"), arguments.value(0));
        } else if (member == u"HoldNextLoad") {
            m_holdNextLoad = true;
        } else if (member == u"IsLoadHeld") {
            result = {m_heldLoad.type() == QDBusMessage::ReplyMessage};
        } else if (member == u"ReleaseLoad") {
            connection.send(std::exchange(m_heldLoad, QDBusMessage()));
        } else if (member == u"RefuseLoad") {
            connection.send(m_heldRequest.createErrorReply(QDBusError::Failed, QStringLiteral("As asked")));
        } else if (member == u"SetJob") {
            const QVariantMap job = {{QStringLiteral("id"), arguments.value(0)},
                                     {QStringLiteral("fraction"), arguments.value(1)},
                                     {QStringLiteral("stage"), arguments.value(2)}};
            change(connection, prefix + QStringLiteral("Nexus1.Updates"), QStringLiteral("Jobs"),
                   QVariant::fromValue(MapList{job}));
        } else if (member == u"ReplySlow") {
            connection.send(m_waiting.createReply());
        } else if (member == u"Crash") {
            std::_Exit(1);
        }
        return connection.send(message.createReply(result));
    }

    QHash<QString, QVariantMap> m_properties;
    QString m_lastCall;
    bool m_interactive = false;
    QDBusMessage m_waiting;
    bool m_holdNextLoad = false;
    QDBusMessage m_heldRequest;
    QDBusMessage m_heldLoad;
};
} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    qDBusRegisterMetaType<MapList>();
    MockService service;
    QDBusConnection bus = QDBusConnection::sessionBus();
    // Objects first: a call can arrive as soon as the name is taken.
    if (app.arguments().size() != 2 ||
        !bus.registerVirtualObject(QStringLiteral("/"), &service, QDBusConnection::SubPath) ||
        !bus.registerService(app.arguments().at(1))) {
        return 1;
    }
    QObject::connect(&app, &QCoreApplication::aboutToQuit, [&bus] { bus.unregisterObject(QStringLiteral("/")); });
    // Ends with the private bus.
    bus.connect(QString(), QStringLiteral("/org/freedesktop/DBus/Local"), QStringLiteral("org.freedesktop.DBus.Local"),
                QStringLiteral("Disconnected"), &app, SLOT(quit()));
    return QCoreApplication::exec();
}

#include "mockservice.moc"
