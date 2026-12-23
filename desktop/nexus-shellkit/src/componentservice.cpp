#include "componentservice.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QLoggingCategory>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcService, "nexus.shellkit.service")

ComponentService &ComponentService::instance()
{
    static ComponentService service;
    return service;
}

ComponentService *ComponentService::create(QQmlEngine * /*qmlEngine*/, QJSEngine * /*jsEngine*/)
{
    QJSEngine::setObjectOwnership(&instance(), QJSEngine::CppOwnership);
    return &instance();
}

QString ComponentService::serviceName(const QString &component)
{
    return "io.github.davidgelmann.NexusShell."_L1 + component;
}

QString ComponentService::objectPath()
{
    return u"/io/github/davidgelmann/NexusShell"_s;
}

QString ComponentService::interfaceName()
{
    return u"io.github.davidgelmann.NexusShell.Component"_s;
}

ComponentService::Registration ComponentService::registerAs(const QString &component)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qCWarning(lcService) << "No session bus. Other components cannot reach" << component;
        return Registration::NoBus;
    }
    // The object comes first, so it is there as soon as the name is.
    if (!bus.registerObject(objectPath(), this,
                            QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals)) {
        qCWarning(lcService) << "Cannot register the D-Bus object:" << bus.lastError().message();
    }
    const auto reply = bus.interface()->registerService(serviceName(component));
    return reply.value() == QDBusConnectionInterface::ServiceRegistered ? Registration::Done
                                                                        : Registration::AlreadyRunning;
}

void ComponentService::setStatus(const QVariantMap &status)
{
    if (m_status == status) {
        return;
    }
    m_status = status;
    Q_EMIT statusChanged();
    Q_EMIT StatusChanged(m_status);
}

void ComponentService::Toggle(const QString &view)
{
    Q_EMIT toggleRequested(view);
}

void ComponentService::Show(const QString &view)
{
    Q_EMIT showRequested(view);
}

void ComponentService::Hide()
{
    Q_EMIT hideRequested();
}
