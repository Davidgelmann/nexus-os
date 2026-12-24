#include "essentialpackages.h"

#include <QRegularExpression>

#include <algorithm>
#include <iterator>

using namespace Qt::StringLiterals;

bool isEssentialPackage(const QString &name)
{
    // The first group covers a whole family, such as "systemd-sysv". The second
    // covers one package whose name can end in a library version.
    static const QRegularExpression pattern(
        uR"(\A(?:(?:nexus|kwin|systemd|libsystemd|linux|grub|shim|sddm|ubuntu|initramfs-tools|cryptsetup|btrfs|lvm2|e2fsprogs|apparmor|xdg-desktop-portal|)"
        uR"(plasma-(?:desktop|workspace|framework|integration|activities|nm|pa|session))(?:-.+)?|)"
        uR"((?:dbus|dbus-user-session|dbus-daemon|apt|dpkg|libc|libpam|libstdc\+\+|polkitd|polkit-kde-agent|packagekit|flatpak|)"
        uR"(appstream|network-manager|pipewire|wireplumber|xwayland|dracut|sudo|bash|coreutils|util-linux|base-files|)"
        uR"(tar|gzip|grep|sed|findutils|diffutils|debianutils|dash|hostname|mount|perl-base|base-passwd|bsdutils|)"
        uR"(ncurses-base|ncurses-bin|init-system-helpers|sysvinit-utils|libcrypt|libgcc-s|zlib|)"
        uR"(login|passwd|init|udev|layer-shell-qt|kactivitymanagerd|kscreen|powerdevil|kio|libkf6[a-z]+|libkf6i18n|)"
        uR"(libqt6(?:core|gui|qml|quick|dbus|network|svg)|libgl1-mesa-dri|mesa-vulkan-drivers)[0-9tg.]*(?:-[0-9]+)?)\z)"_s);
    return pattern.match(name.section(u':', 0, 0)).hasMatch();
}

QStringList essentialPackages(const QStringList &names)
{
    QStringList result;
    std::copy_if(names.cbegin(), names.cend(), std::back_inserter(result), &isEssentialPackage);
    return result;
}
