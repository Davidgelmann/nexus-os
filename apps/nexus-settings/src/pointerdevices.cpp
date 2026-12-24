#include "pointerdevices.h"

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QLoggingCategory>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcPointer, "nexus.settings.pointer")

namespace
{

QString service()
{
    return u"org.kde.KWin"_s;
}

QString managerPath()
{
    return u"/org/kde/KWin/InputDevice"_s;
}

QString managerInterface()
{
    return u"org.kde.KWin.InputDeviceManager"_s;
}

QString deviceInterface()
{
    return u"org.kde.KWin.InputDevice"_s;
}

QDBusMessage propertyCall(const QString &path, const QString &method)
{
    return QDBusMessage::createMethodCall(service(), path, u"org.freedesktop.DBus.Properties"_s, method);
}

/// Name of the property that says whether a device has a setting.
QString supportProperty(const QString &property)
{
    static const QHash<QString, QString> names{
        {u"pointerAcceleration"_s, u"supportsPointerAcceleration"_s},
        {u"pointerAccelerationProfileFlat"_s, u"supportsPointerAccelerationProfileFlat"_s},
        {u"pointerAccelerationProfileAdaptive"_s, u"supportsPointerAccelerationProfileAdaptive"_s},
        {u"naturalScroll"_s, u"supportsNaturalScroll"_s},
        {u"leftHanded"_s, u"supportsLeftHanded"_s},
        {u"disableWhileTyping"_s, u"supportsDisableWhileTyping"_s},
        // A count of fingers, 0 without tapping.
        {u"tapToClick"_s, u"tapFingerCount"_s},
    };
    return names.value(property);
}

} // namespace

PointerDevices::PointerDevices(QObject *parent)
    : PointerDevices(QDBusConnection::sessionBus(), parent)
{
}

PointerDevices::PointerDevices(const QDBusConnection &bus, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
    , m_watcher(service(), bus, QDBusServiceWatcher::WatchForOwnerChange)
{
    connect(&m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &PointerDevices::refresh);
    for (const QString &signal : {u"deviceAdded"_s, u"deviceRemoved"_s}) {
        m_bus.connect(service(), managerPath(), managerInterface(), signal, this, SLOT(refresh()));
    }
    refresh();
}

void PointerDevices::refresh()
{
    QDBusMessage message = propertyCall(managerPath(), u"Get"_s);
    message << managerInterface() << u"devicesSysNames"_s;
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *watcher;
        m_ready = !reply.isError();
        m_order.clear();
        m_devices.clear();
        if (m_ready) {
            // The name becomes part of an object path.
            static const QRegularExpression valid(u"^[A-Za-z0-9_]+$"_s);
            m_order = reply.value().variant().toStringList().filter(valid);
            for (const QString &sysName : std::as_const(m_order)) {
                fetchDevice(sysName);
            }
        } else {
            qCInfo(lcPointer) << "KWin does not list input devices:" << reply.error().message();
        }
        Q_EMIT changed();
    });
}

void PointerDevices::fetchDevice(const QString &sysName)
{
    QDBusMessage message = propertyCall(managerPath() + u'/' + sysName, u"GetAll"_s);
    message << deviceInterface();
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, sysName] {
        watcher->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *watcher;
        if (reply.isError()) {
            qCWarning(lcPointer) << "Cannot read" << sysName << reply.error().message();
            return;
        }
        m_devices.insert(sysName, reply.value());
        Q_EMIT changed();
    });
}

QStringList PointerDevices::devices(bool touchpad) const
{
    QStringList result;
    for (const QString &sysName : m_order) {
        const QVariantMap device = m_devices.value(sysName);
        if (device.value(u"pointer"_s).toBool() && device.value(u"touchpad"_s).toBool() == touchpad) {
            result.append(sysName);
        }
    }
    return result;
}

QVariantMap PointerDevices::describe(bool touchpad) const
{
    const QStringList found = devices(touchpad);
    if (found.isEmpty()) {
        return {};
    }
    QVariantMap result = m_devices.value(found.constFirst());
    QStringList names;
    for (const QString &sysName : found) {
        names.append(m_devices.value(sysName).value(u"name"_s).toString());
    }
    names.removeDuplicates();
    result.insert(u"names"_s, names);
    return result;
}

void PointerDevices::set(bool touchpad, const QString &property, const QVariant &value)
{
    const QString support = supportProperty(property);
    if (support.isEmpty()) {
        qCWarning(lcPointer) << "Refusing to set" << property;
        return;
    }
    const QStringList targets = devices(touchpad);
    for (const QString &sysName : targets) {
        const QVariantMap device = m_devices.value(sysName);
        if (!device.value(support).toBool()) {
            continue;
        }
        QVariant typed = value;
        if (!typed.convert(device.value(property).metaType())) {
            qCWarning(lcPointer) << "Wrong type for" << property;
            return;
        }
        QDBusMessage message = propertyCall(managerPath() + u'/' + sysName, u"Set"_s);
        message << deviceInterface() << property << QVariant::fromValue(QDBusVariant(typed));
        auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(message), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, sysName] {
            watcher->deleteLater();
            const QDBusPendingReply<> reply = *watcher;
            if (reply.isError()) {
                qCWarning(lcPointer) << "Cannot change" << sysName << reply.error().message();
                Q_EMIT failed(tr("The setting could not be changed: %1").arg(reply.error().message()));
            }
            // KWin can refuse a value without an error.
            fetchDevice(sysName);
        });
    }
}
