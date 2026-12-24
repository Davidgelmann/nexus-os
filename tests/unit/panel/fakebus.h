#pragma once

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusVirtualObject>
#include <QStringList>
#include <QVariantMap>

using MapList = QList<QVariantMap>;

/// D-Bus objects with fixed answers for tests. Each records the calls that it
/// gets as "Method argument argument" and emits received() for them.
class FakeObject : public QDBusVirtualObject
{
    Q_OBJECT

public:
    FakeObject(const QDBusConnection &bus, const QString &path, const QString &interface,
               const QVariantMap &properties);

    /// Changes a property and announces it.
    void change(const QString &property, const QVariant &value);
    void emitSignal(const QString &name, const QVariantList &arguments = {});

    QStringList calls;
    /// Methods that answer with an error, by name.
    QVariantMap errors;
    /// Answers with one value, by method name.
    QVariantMap answers;

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override;
    QString introspect(const QString &path) const override;

Q_SIGNALS:
    void received(const QString &call);

protected:
    /// Answer to a method. The default is the one in `answers`.
    virtual QVariantList answer(const QString &method, const QVariantList &arguments);

    QDBusConnection m_bus;
    QString m_path;
    QString m_interface;
    QVariantMap m_properties;
};

/// One node of a com.canonical.dbusmenu layout.
struct MenuNode {
    int id = 0;
    QVariantMap properties;
    QVariantList children;
};
Q_DECLARE_METATYPE(MenuNode)
QDBusArgument &operator<<(QDBusArgument &argument, const MenuNode &node);
const QDBusArgument &operator>>(const QDBusArgument &argument, MenuNode &node);

class FakeMenu : public FakeObject
{
    Q_OBJECT

public:
    FakeMenu(const QDBusConnection &bus, const QString &path);

    MenuNode root;

protected:
    QVariantList answer(const QString &method, const QVariantList &arguments) override;
};

/// The properties that the four services have on a laptop.
QVariantMap laptopProperties(const QString &service);
FakeObject *createNexusObject(const QDBusConnection &bus, const QString &service);
QVariantMap trayItemProperties(const QString &title, const QString &iconName);
