#include "sessionactions.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QLoggingCategory>

#include <memory>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcSession, "nexus.panel.session")

namespace
{
QString lockService()
{
    return u"org.freedesktop.ScreenSaver"_s;
}

QString shutdownService()
{
    return u"org.kde.Shutdown"_s;
}

QString promptService()
{
    return u"org.kde.LogoutPrompt"_s;
}
} // namespace

SessionActions::SessionActions(QObject *parent)
    : QObject(parent)
{
    m_watcher.setConnection(QDBusConnection::sessionBus());
    m_watcher.setWatchMode(QDBusServiceWatcher::WatchForOwnerChange);
    m_watcher.setWatchedServices({lockService(), shutdownService(), promptService()});
    connect(&m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &SessionActions::refresh);
    refresh();
}

void SessionActions::refresh()
{
    // Running services and those that start on demand both count. Only both
    // answers together tell that a service is missing.
    const auto names = std::make_shared<QStringList>();
    for (const QString &method : {u"ListNames"_s, u"ListActivatableNames"_s}) {
        const QDBusMessage message = QDBusMessage::createMethodCall(
            u"org.freedesktop.DBus"_s, u"/org/freedesktop/DBus"_s, u"org.freedesktop.DBus"_s, method);
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this,
                [this, names, last = method == "ListActivatableNames"_L1](QDBusPendingCallWatcher *finished) {
                    finished->deleteLater();
                    const QDBusPendingReply<QStringList> reply = *finished;
                    if (!reply.isError()) {
                        names->append(reply.value());
                    }
                    // The answers arrive in the order of the calls.
                    if (last) {
                        m_lock = names->contains(lockService());
                        m_shutdown = names->contains(shutdownService());
                        m_prompt = names->contains(promptService());
                        Q_EMIT changed();
                    }
                });
    }
}

void SessionActions::lock()
{
    call(lockService(), u"/org/freedesktop/ScreenSaver"_s, lockService(), u"Lock"_s);
}

void SessionActions::logOut()
{
    if (m_shutdown) {
        call(shutdownService(), u"/Shutdown"_s, shutdownService(), u"logout"_s);
    } else {
        call(promptService(), u"/LogoutPrompt"_s, promptService(), u"promptLogout"_s);
    }
}

void SessionActions::call(const QString &service, const QString &path, const QString &interface, const QString &method)
{
    const QDBusMessage message = QDBusMessage::createMethodCall(service, path, interface, method);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [service, method](QDBusPendingCallWatcher *finished) {
        finished->deleteLater();
        if (finished->isError()) {
            qCWarning(lcSession) << service << method << "failed:" << finished->error().message();
        }
    });
}
