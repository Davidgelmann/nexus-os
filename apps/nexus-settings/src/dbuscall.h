#pragma once

#include <QDBusConnection>

#include <functional>

class QDBusMessage;
class QObject;

/// Sends `message` and gives the answer, or the error, to `finished`. Never if
/// `owner` is destroyed before that. `timeout` is in milliseconds, -1 stands
/// for the usual one of D-Bus.
void callAsync(const QDBusConnection &bus, const QDBusMessage &message, QObject *owner,
               const std::function<void(const QDBusMessage &reply)> &finished, int timeout = -1);
