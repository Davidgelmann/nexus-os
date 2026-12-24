#pragma once

#include <QDBusServiceWatcher>
#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>

/// Another running shell component, seen over D-Bus. See ComponentService.
///
///     RemoteComponent { id: launcher; component: "Launcher" }
///     onClicked: launcher.toggle("")
class RemoteComponent : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString component READ component WRITE setComponent NOTIFY componentChanged REQUIRED)
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    /// Empty while the component is not running.
    Q_PROPERTY(QVariantMap status READ status NOTIFY statusChanged)

public:
    explicit RemoteComponent(QObject *parent = nullptr);

    [[nodiscard]] QString component() const { return m_component; }
    void setComponent(const QString &component);
    [[nodiscard]] bool available() const { return m_available; }
    [[nodiscard]] QVariantMap status() const { return m_status; }

    Q_INVOKABLE void toggle(const QString &view = {}) { call(QStringLiteral("Toggle"), {view}); }
    Q_INVOKABLE void show(const QString &view = {}) { call(QStringLiteral("Show"), {view}); }
    Q_INVOKABLE void hide() { call(QStringLiteral("Hide"), {}); }

Q_SIGNALS:
    void componentChanged();
    void availableChanged();
    void statusChanged();

private Q_SLOTS:
    void updateStatus(const QVariantMap &status);

private:
    void call(const QString &method, const QVariantList &arguments);
    void setAvailable(bool available);
    void fetchStatus();

    QString m_component;
    bool m_available = false;
    QVariantMap m_status;
    QDBusServiceWatcher m_watcher;
};
