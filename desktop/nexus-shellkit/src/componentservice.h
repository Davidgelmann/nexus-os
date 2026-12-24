#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>

/// This component's own D-Bus object, through which the other components open
/// and close its interface. It also makes the component single instance.
///
/// Service `io.github.davidgelmann.NexusShell.NAME`, object
/// `/io/github/davidgelmann/NexusShell`, interface
/// `io.github.davidgelmann.NexusShell.Component`. A view names a part of the
/// interface, for example "history". Empty is the main one.
class ComponentService : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_CLASSINFO("D-Bus Interface", "io.github.davidgelmann.NexusShell.Component")

    /// State for other components, for example the number of unread
    /// notifications. Set it from QML. Values must be simple D-Bus types.
    Q_PROPERTY(QVariantMap status READ status WRITE setStatus NOTIFY statusChanged)

public:
    /// Used by QML. There is one service in a process, and runShellComponent()
    /// owns it.
    static ComponentService *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);
    static ComponentService &instance();

    static QString serviceName(const QString &component);
    static QString objectPath();
    static QString interfaceName();

    enum class Registration {
        Done,
        AlreadyRunning,
        NoBus
    };
    Registration registerAs(const QString &component);

    [[nodiscard]] QVariantMap status() const { return m_status; }
    void setStatus(const QVariantMap &status);

public Q_SLOTS:
    Q_SCRIPTABLE void Toggle(const QString &view);
    Q_SCRIPTABLE void Show(const QString &view);
    Q_SCRIPTABLE void Hide();
    Q_SCRIPTABLE QVariantMap Status() const { return m_status; }

Q_SIGNALS:
    Q_SCRIPTABLE void StatusChanged(const QVariantMap &status);

    void toggleRequested(const QString &view);
    void showRequested(const QString &view);
    void hideRequested();
    void statusChanged();

private:
    // Private, because QML prefers a public one over create() and would then
    // make a second object that is not on the bus.
    ComponentService() = default;

    QVariantMap m_status;
};
