#pragma once

#include <QDBusConnection>
#include <QDBusServiceWatcher>
#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>

/// Mice and touchpads of KWin. A setting applies to all devices of one kind.
/// KWin stores it for each device in its own file.
class PointerDevices : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    /// KWin answered. There can still be no device.
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    /// Settings of the first device of a kind, by KWin's property names, and
    /// `names`, the list of all devices of that kind. Empty without a device.
    Q_PROPERTY(QVariantMap mouse READ mouse NOTIFY changed)
    Q_PROPERTY(QVariantMap touchpad READ touchpad NOTIFY changed)

public:
    explicit PointerDevices(QObject *parent = nullptr);
    explicit PointerDevices(const QDBusConnection &bus, QObject *parent = nullptr);

    [[nodiscard]] bool ready() const { return m_ready; }
    [[nodiscard]] QVariantMap mouse() const { return describe(false); }
    [[nodiscard]] QVariantMap touchpad() const { return describe(true); }

    /// `property` is one of the names that the page offers, such as
    /// "naturalScroll". Others are refused.
    Q_INVOKABLE void set(bool touchpad, const QString &property, const QVariant &value);

Q_SIGNALS:
    void changed();
    void failed(const QString &message);

private Q_SLOTS:
    void refresh();

private:
    void fetchDevice(const QString &sysName);
    [[nodiscard]] QVariantMap describe(bool touchpad) const;
    [[nodiscard]] QStringList devices(bool touchpad) const;

    QDBusConnection m_bus;
    QDBusServiceWatcher m_watcher;
    QStringList m_order;
    QHash<QString, QVariantMap> m_devices;
    bool m_ready = false;
};
