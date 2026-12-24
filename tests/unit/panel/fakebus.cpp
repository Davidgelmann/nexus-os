#include "fakebus.h"

#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVariant>

using namespace Qt::StringLiterals;

namespace
{
QString propertiesInterface()
{
    return u"org.freedesktop.DBus.Properties"_s;
}
} // namespace

FakeObject::FakeObject(const QDBusConnection &bus, const QString &path, const QString &interface,
                       const QVariantMap &properties)
    : m_bus(bus)
    , m_path(path)
    , m_interface(interface)
    , m_properties(properties)
{
    qDBusRegisterMetaType<MapList>();
    m_bus.registerVirtualObject(path, this);
}

void FakeObject::change(const QString &property, const QVariant &value)
{
    m_properties[property] = value;
    QDBusMessage signal = QDBusMessage::createSignal(m_path, propertiesInterface(), u"PropertiesChanged"_s);
    signal << m_interface << QVariantMap{{property, value}} << QStringList();
    m_bus.send(signal);
}

void FakeObject::emitSignal(const QString &name, const QVariantList &arguments)
{
    QDBusMessage signal = QDBusMessage::createSignal(m_path, m_interface, name);
    signal.setArguments(arguments);
    m_bus.send(signal);
}

bool FakeObject::handleMessage(const QDBusMessage &message, const QDBusConnection &connection)
{
    const QVariantList arguments = message.arguments();
    if (message.interface() == propertiesInterface()) {
        if (message.member() == "GetAll"_L1) {
            return connection.send(message.createReply(m_properties));
        }
        if (message.member() == "Get"_L1) {
            const QVariant value = m_properties.value(arguments.value(1).toString());
            return connection.send(message.createReply(QVariant::fromValue(QDBusVariant(value))));
        }
        const QString name = arguments.value(1).toString();
        const QVariant value = arguments.value(2).value<QDBusVariant>().variant();
        connection.send(message.createReply());
        const QString call = u"Set %1 %2"_s.arg(name, value.toString());
        calls.append(call);
        Q_EMIT received(call);
        change(name, value);
        return true;
    }

    QStringList parts{message.member()};
    for (const QVariant &argument : arguments) {
        parts.append(argument.toString());
    }
    const QString call = parts.join(u' ').trimmed();
    calls.append(call);
    Q_EMIT received(call);
    if (errors.contains(message.member())) {
        return connection.send(message.createErrorReply(errors.value(message.member()).toString(), u"Fake error"_s));
    }
    return !message.isReplyRequired() || connection.send(message.createReply(answer(message.member(), arguments)));
}

QString FakeObject::introspect(const QString & /*path*/) const
{
    return {};
}

QVariantList FakeObject::answer(const QString &method, const QVariantList & /*arguments*/)
{
    return answers.contains(method) ? QVariantList{answers.value(method)} : QVariantList();
}

QDBusArgument &operator<<(QDBusArgument &argument, const MenuNode &node)
{
    argument.beginStructure();
    argument << node.id << node.properties;
    argument.beginArray(QMetaType::fromType<QDBusVariant>());
    for (const QVariant &child : node.children) {
        argument << QDBusVariant(child);
    }
    argument.endArray();
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, MenuNode & /*node*/)
{
    // Only sent, never read. Qt needs both directions, and this return type.
    // NOLINTNEXTLINE(bugprone-return-const-ref-from-parameter)
    return argument;
}

FakeMenu::FakeMenu(const QDBusConnection &bus, const QString &path)
    : FakeObject(bus, path, u"com.canonical.dbusmenu"_s, {{u"Version"_s, 3U}, {u"Status"_s, u"normal"_s}})
{
    qDBusRegisterMetaType<MenuNode>();
    const auto entry = [](int id, const QVariantMap &properties, const QVariantList &children = {}) {
        return QVariant::fromValue(MenuNode{id, properties, children});
    };
    root.properties = {{u"children-display"_s, u"submenu"_s}};
    root.children = {
        entry(1, {{u"label"_s, u"_Open window"_s}, {u"icon-name"_s, u"window-new"_s}}),
        entry(2, {{u"label"_s, u"Show_ notifications"_s}, {u"toggle-type"_s, u"checkmark"_s}, {u"toggle-state"_s, 1}}),
        entry(3, {{u"label"_s, u"Status"_s}, {u"children-display"_s, u"submenu"_s}},
              {entry(31, {{u"label"_s, u"Online"_s}, {u"toggle-type"_s, u"radio"_s}, {u"toggle-state"_s, 1}}),
               entry(32, {{u"label"_s, u"Away"_s}, {u"toggle-type"_s, u"radio"_s}, {u"toggle-state"_s, 0}})}),
        entry(4, {{u"type"_s, u"separator"_s}}),
        entry(5, {{u"label"_s, u"Synchronise"_s}, {u"enabled"_s, false}}),
        entry(6, {{u"label"_s, u"Hidden"_s}, {u"visible"_s, false}}),
        entry(7, {{u"label"_s, u"Quit"_s}}),
    };
}

QVariantList FakeMenu::answer(const QString &method, const QVariantList & /*arguments*/)
{
    if (method == "GetLayout"_L1) {
        return {1U, QVariant::fromValue(root)};
    }
    if (method == "AboutToShow"_L1) {
        return {false};
    }
    return {};
}

QVariantMap laptopProperties(const QString &service)
{
    if (service == "Network"_L1) {
        return {{u"Available"_s, true},
                {u"State"_s, u"connected"_s},
                {u"Connectivity"_s, u"full"_s},
                {u"PrimaryType"_s, u"wifi"_s},
                {u"PrimaryName"_s, u"Test network"_s},
                {u"PrimaryStrength"_s, QVariant::fromValue(uchar(64))},
                {u"NetworkingEnabled"_s, true},
                {u"WifiAvailable"_s, true},
                {u"WifiEnabled"_s, true}};
    }
    if (service == "Audio"_L1) {
        const MapList outputs{{{u"id"_s, 1U}, {u"name"_s, u"speaker"_s}, {u"default"_s, true}}};
        return {{u"Available"_s, true},
                {u"Outputs"_s, QVariant::fromValue(outputs)},
                {u"Volume"_s, 0.5},
                {u"Muted"_s, false}};
    }
    if (service == "Power"_L1) {
        return {{u"Available"_s, true},
                {u"HasBattery"_s, true},
                {u"OnBattery"_s, true},
                {u"Percentage"_s, 72.0},
                {u"State"_s, u"discharging"_s},
                {u"SecondsToEmpty"_s, qint64(3 * 3600 + 25 * 60)},
                {u"SecondsToFull"_s, qint64(0)},
                {u"Profile"_s, u"balanced"_s},
                {u"Profiles"_s, QStringList{u"power-saver"_s, u"balanced"_s, u"performance"_s}},
                {u"HasBacklight"_s, true},
                {u"Brightness"_s, 0.8},
                {u"Actions"_s, QStringList{u"suspend"_s, u"reboot"_s, u"power-off"_s}}};
    }
    const MapList devices{{{u"name"_s, u"Test headphones"_s}, {u"connected"_s, true}}};
    return {{u"Available"_s, true}, {u"Enabled"_s, true}, {u"Devices"_s, QVariant::fromValue(devices)}};
}

FakeObject *createNexusObject(const QDBusConnection &bus, const QString &service)
{
    // The metatype must be known before the values are sent.
    qDBusRegisterMetaType<MapList>();
    return new FakeObject(bus, "/io/github/davidgelmann/Nexus1/"_L1 + service,
                          "io.github.davidgelmann.Nexus1."_L1 + service, laptopProperties(service));
}

QVariantMap trayItemProperties(const QString &title, const QString &iconName)
{
    return {{u"Id"_s, title.toLower()}, {u"Title"_s, title},
            {u"Status"_s, u"Active"_s}, {u"IconName"_s, iconName},
            {u"ItemIsMenu"_s, false},   {u"Menu"_s, QVariant::fromValue(QDBusObjectPath(u"/Menu"_s))}};
}
