#include "processrole.h"

#include <QStringList>

using namespace Qt::StringLiterals;

ProcessRole::Role ProcessRole::of(const QString &name)
{
    static const QStringList session{
        u"systemd"_s,
        u"(sd-pam)"_s,
        u"init"_s,
        u"dbus-daemon"_s,
        u"dbus-broker"_s,
        u"dbus-broker-launch"_s,
        u"kwin_wayland"_s,
        u"kwin_wayland_wrapper"_s,
        u"startplasma-wayland"_s,
        u"plasma_session"_s,
        u"ksmserver"_s,
        u"sddm-helper"_s,
    };
    static const QStringList desktop{
        u"plasmashell"_s,
        u"kded6"_s,
        u"Xwayland"_s,
        u"xdg-desktop-portal"_s,
        u"xdg-desktop-portal-kde"_s,
        u"pipewire"_s,
        u"wireplumber"_s,
        u"pipewire-pulse"_s,
        u"nexus-shell"_s,
        u"nexus-background"_s,
        u"nexus-dock"_s,
        u"nexus-launcher"_s,
        u"nexus-notifications"_s,
        u"nexus-panel"_s,
        u"nexus-services"_s,
    };
    if (session.contains(name)) {
        return Session;
    }
    return desktop.contains(name) ? Desktop : Program;
}
