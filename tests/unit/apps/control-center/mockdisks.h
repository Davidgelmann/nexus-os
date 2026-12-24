#pragma once

#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QMap>
#include <QObject>
#include <QVariantMap>

using MockInterfaces = QMap<QString, QVariantMap>;
using MockObjects = QMap<QDBusObjectPath, MockInterfaces>;
Q_DECLARE_METATYPE(MockInterfaces)
Q_DECLARE_METATYPE(MockObjects)

/// The part of UDisks2 that lists the disks.
class MockDisks : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.DBus.ObjectManager")

public:
    MockDisks()
    {
        qDBusRegisterMetaType<MockInterfaces>();
        qDBusRegisterMetaType<MockObjects>();
        const QString drive = QStringLiteral("org.freedesktop.UDisks2.Drive");
        add("ssd", {{drive, properties("Samsung SSD 990 PRO", "", 1000204886016, 0, "")}});
        add("old", {{drive, properties("ST2000DM008", "Seagate", 2000398934016, 7200, "")},
                    {drive + QStringLiteral(".Ata"), {{QStringLiteral("SmartFailing"), true}}}});
        add("reader", {{drive, properties("Card Reader", "Generic", 0, -1, "usb")}});
        add("manager", {{QStringLiteral("org.freedesktop.UDisks2.Manager"), {}}});
    }

public Q_SLOTS:
    MockObjects GetManagedObjects() { return m_objects; }

private:
    static QVariantMap properties(const char *model, const char *vendor, quint64 size, int rotation, const char *bus)
    {
        return {{QStringLiteral("Model"), QString::fromLatin1(model)},
                {QStringLiteral("Vendor"), QString::fromLatin1(vendor)},
                {QStringLiteral("Size"), size},
                {QStringLiteral("RotationRate"), rotation},
                {QStringLiteral("ConnectionBus"), QString::fromLatin1(bus)},
                {QStringLiteral("Removable"), false}};
    }

    void add(const char *name, const MockInterfaces &interfaces)
    {
        m_objects.insert(QDBusObjectPath(QStringLiteral("/org/freedesktop/UDisks2/drives/") + QLatin1StringView(name)),
                         interfaces);
    }

    MockObjects m_objects;
};
