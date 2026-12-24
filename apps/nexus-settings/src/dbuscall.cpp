#include "dbuscall.h"

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>

void callAsync(const QDBusConnection &bus, const QDBusMessage &message, QObject *owner,
               const std::function<void(const QDBusMessage &reply)> &finished, int timeout)
{
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message, timeout), owner);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, owner, [watcher, finished] {
        watcher->deleteLater();
        finished(watcher->reply());
    });
}
