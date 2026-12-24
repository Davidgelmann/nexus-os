#include "hostsettings.h"

#include <QRegularExpression>

using namespace Qt::StringLiterals;

HostSettings::HostSettings(QObject *parent)
    : HostSettings(QDBusConnection::systemBus(), parent)
{
}

HostSettings::HostSettings(const QDBusConnection &bus, QObject *parent)
    : SystemService(bus, {.name = u"org.freedesktop.hostname1"_s, .path = u"/org/freedesktop/hostname1"_s}, parent)
{
}

QString HostSettings::name() const
{
    const QString name = value(u"StaticHostname"_s).toString();
    return name.isEmpty() ? value(u"Hostname"_s).toString() : name;
}

bool HostSettings::isValidName(const QString &name)
{
    static const QRegularExpression pattern(u"^[A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?\\z"_s);
    return pattern.match(name).hasMatch();
}

void HostSettings::setName(const QString &name)
{
    if (!isValidName(name)) {
        Q_EMIT failed(tr("Use only letters, digits and hyphens, at most 63 characters."));
        return;
    }
    if (name != this->name()) {
        change(u"SetStaticHostname"_s, {name, true});
    }
}
