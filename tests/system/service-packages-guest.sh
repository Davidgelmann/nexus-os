#!/usr/bin/env bash
# The part of service-packages.sh that runs in its throw-away container.
#
# Usage: tests/system/service-packages-guest.sh install|test
#
#   install     install the packages, before systemd runs, as an image build does
#   test        use and remove them, while systemd runs
#   -h, --help  show this help
#
# Exit codes: 0 success, 1 failed, 2 usage, 4 not in the container.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/../../tools/lib/common.sh"

[[ "${1:-}" != -h && "${1:-}" != --help ]] || { print_help "$0" && exit 0; }
[[ $# -eq 1 && ("$1" == install || "$1" == test) ]] || die "$EXIT_USAGE" "Say install or test. See --help."
[[ "$EUID" == 0 && -f /packages/nexus-services.deb ]] ||
    die "$EXIT_PLATFORM" "This changes the system. Start it through tests/system/service-packages.sh."

readonly USER_NAME=tester
readonly USER_ID=1500
readonly NAME=io.github.davidgelmann.Nexus1
readonly RECOVERY=io.github.davidgelmann.NexusRecovery1
readonly FLATPAK_PATH=/io/github/davidgelmann/Nexus1/Flatpak
export DEBIAN_FRONTEND=noninteractive

step() { printf -- '--- %s\n' "$*"; }
fail() { die "$EXIT_FAILURE" "$*"; }
apt_get() { apt-get -qq -y -o Dpkg::Use-Pty=0 "$@"; }

if [[ "$1" == install ]]; then
    # Image builds do not start services either, but the container keeps running.
    apt_get update
    apt_get install --no-install-recommends /packages/nexus-services.deb /packages/nexus-recovery.deb \
        gpg gpg-agent libpam-systemd systemd-sysv unattended-upgrades
    rm -f /usr/sbin/policy-rc.d
    exit 0
fi

# as_user COMMAND...: runs in the session of the user, with a time limit.
as_user() {
    runuser -u "$USER_NAME" -- env -C / HOME="/home/$USER_NAME" XDG_RUNTIME_DIR="/run/user/$USER_ID" \
        DBUS_SESSION_BUS_ADDRESS="unix:path=/run/user/$USER_ID/bus" timeout 60 "$@"
}

# check_properties INTERFACE OBJECT COMMAND...: COMMAND is busctl for the right
# bus. The object must have every property of the interface file.
check_properties() {
    local interface="$1" object="$2" values property
    shift 2
    values="$("$@" --json=short call "$SERVICE" "$object" org.freedesktop.DBus.Properties GetAll s "$interface")"
    while read -r property; do
        [[ "$values" == *"\"$property\":{"* ]] || fail "$interface has no property $property: $values"
    done < <(sed -n 's/.*<property name="\([^"]*\)".*/\1/p' "/workspace/system/interfaces/$interface.xml")
    printf 'ok %s\n' "$interface"
}

# check_services COMMAND...: all objects of nexus-services.
check_services() {
    local part SERVICE="$NAME"
    for part in Hardware Power Network Bluetooth Audio Updates Flatpak; do
        check_properties "$NAME.$part" "/io/github/davidgelmann/Nexus1/$part" "$@"
    done
}

# flatpak_job METHOD SIGNATURE ARGUMENT...: starts a job and waits for its end.
flatpak_job() {
    local signals=/tmp/signals monitor job result
    as_user dbus-monitor --session "type='signal',interface='$NAME.Flatpak',member='JobFinished'" >"$signals" 2>&1 &
    monitor=$!
    # The first thing that a monitor sees is the loss of its own name.
    timeout 20 sh -c "until grep -q NameLost '$signals'; do sleep 0.1; done" || fail "Cannot listen to the bus."
    job="$(as_user busctl --user --json=short call "$NAME" "$FLATPAK_PATH" "$NAME.Flatpak" "$@" |
        sed -n 's/.*"data":\["\([^"]*\)"\].*/\1/p')"
    [[ -n "$job" ]] || fail "$1 gave no job."
    timeout 60 sh -c "until grep -A 3 'string \"$job\"' '$signals' | grep -q boolean; do sleep 0.1; done" ||
        fail "$1 did not end."
    kill "$monitor" 2>/dev/null || true
    wait "$monitor" || true
    result="$(grep -A 3 "string \"$job\"" "$signals")"
    [[ "$result" == *"boolean true"* ]] || fail "$1 failed: $result"
}

step "The files are as built, and image builds did not touch the boot loader"
dpkg --verify nexus-services nexus-recovery | grep . && fail "Files differ from the packages."
[[ ! -e /boot/grub/grub.cfg ]] || fail "The installation wrote a GRUB menu."

step "Units"
systemd-analyze verify /usr/lib/systemd/system/nexus-recovery.service /usr/lib/systemd/system/nexus-recovery-update.service
useradd --create-home --uid "$USER_ID" --shell /bin/bash "$USER_NAME"
loginctl enable-linger "$USER_NAME"
timeout 30 sh -c "until [ -S /run/user/$USER_ID/bus ]; do sleep 0.1; done" || fail "The session did not start."
as_user systemd-analyze --user verify /usr/lib/systemd/user/nexus-services.service

step "D-Bus starts nexus-services as a systemd unit of the user"
check_services as_user busctl --user
pid="$(as_user systemctl --user show -P MainPID nexus-services.service)"
grep -q "^Uid:[[:space:]]${USER_ID}[[:space:]]" "/proc/$pid/status" || fail "Not running as the user."
grep -q '^Max core file size  *0 ' "/proc/$pid/limits" || fail "A crash would write passwords to the disk."

step "It starts again after a crash"
kill -KILL "$pid"
timeout 30 sh -c "until [ \"\$(systemctl --user -M $USER_NAME@ show -P NRestarts nexus-services.service)\" = 1 ]; do sleep 0.1; done" ||
    fail "systemd did not start it again."
check_services as_user busctl --user >/dev/null

step "A session bus without systemd can start it too"
export -f check_services check_properties fail die log_error
export NAME EXIT_FAILURE
runuser -u "$USER_NAME" -- env -C / HOME="/home/$USER_NAME" timeout 60 dbus-run-session -- \
    bash -euo pipefail -c 'check_services busctl --user'

step "Flathub is a source"
as_user busctl --user get-property "$NAME" "$FLATPAK_PATH" "$NAME.Flatpak" Remotes | grep -q '"flathub"' ||
    fail "Flathub is missing."

step "A Flatpak application can be installed and removed with its data"
work="$(mktemp -d)"
gpg_home="$work/gnupg"
install -d -m 700 "$gpg_home"
gpg --homedir "$gpg_home" --batch --quiet --passphrase '' --quick-generate-key nexus-test default default never
gpg --homedir "$gpg_home" --batch --export nexus-test >"$work/key.gpg"
key="$(gpg --homedir "$gpg_home" --batch --quiet --with-colons --list-keys nexus-test | awk -F: '$1 == "fpr" { print $10; exit }')"
arch="$(flatpak --default-arch)"
mkdir -p "$work/runtime/files" "$work/app/files" "$work/app/export"
printf '%s\n' '[Runtime]' 'name=org.test.Platform' "runtime=org.test.Platform/$arch/1" "sdk=org.test.Platform/$arch/1" >"$work/runtime/metadata"
printf '%s\n' '[Application]' 'name=org.test.App' "runtime=org.test.Platform/$arch/1" "sdk=org.test.Platform/$arch/1" >"$work/app/metadata"
head -c 200000 /dev/urandom >"$work/app/files/content"
sign=(--gpg-sign="$key" --gpg-homedir="$gpg_home")
flatpak build-export --disable-sandbox --runtime --files=files "${sign[@]}" "$work/repo" "$work/runtime" 1 >/dev/null
flatpak build-export --disable-sandbox --files=files "${sign[@]}" "$work/repo" "$work/app" stable >/dev/null
flatpak build-update-repo "${sign[@]}" "$work/repo" >/dev/null
chmod 755 "$work"
flatpak remote-add --system --gpg-import="$work/key.gpg" test "file://$work/repo"
# Stands in for the person who enters the password.
cat >/etc/polkit-1/rules.d/10-test.rules <<RULES
polkit.addRule(function(action, subject) {
    if (action.id.indexOf("org.freedesktop.Flatpak.") == 0 && subject.user == "$USER_NAME") return "yes";
});
RULES
systemctl restart polkit.service
flatpak_job Install ss test "app/org.test.App/$arch/stable"
cmp "$work/app/files/content" "/var/lib/flatpak/app/org.test.App/current/active/files/content"
as_user mkdir -p "/home/$USER_NAME/.var/app/org.test.App/data"
flatpak_job Uninstall sb "app/org.test.App/$arch/stable" true
[[ ! -e /var/lib/flatpak/app/org.test.App/current/active ]] || fail "The application is still installed."
[[ ! -e "/home/$USER_NAME/.var/app/org.test.App" ]] || fail "The data of the application is still there."

step "D-Bus starts nexus-recoveryd, which does not support this disk"
SERVICE="$RECOVERY" check_properties "$RECOVERY" "/${RECOVERY//.//}" as_user busctl --system
supported="$(as_user busctl --system get-property "$RECOVERY" "/${RECOVERY//.//}" "$RECOVERY" Supported)"
[[ "$supported" == "b false" ]] || fail "Supported is $supported."

step "Ubuntu's defaults install security updates automatically"
settings="$(apt-config dump)"
for value in Update-Package-Lists Unattended-Upgrade; do
    [[ "$settings" == *"APT::Periodic::$value \"1\";"* ]] || fail "APT::Periodic::$value is not 1."
done
# shellcheck disable=SC2016 # APT expands these names
[[ "$settings" == *'Unattended-Upgrade::Allowed-Origins:: "${distro_id}:${distro_codename}-security";'* ]] ||
    fail "Security updates are not allowed."

step "Installing over the packages keeps running services and updates the menu"
mkdir -p /boot/grub
touch /boot/grub/grub.cfg
# The real one needs a disk with a file system that GRUB knows.
printf '%s\n' '#!/bin/sh' 'echo called >>/run/update-grub' >/usr/sbin/update-grub
chmod 755 /usr/sbin/update-grub
pid="$(as_user systemctl --user show -P MainPID nexus-services.service)"
apt_get install --reinstall /packages/nexus-services.deb /packages/nexus-recovery.deb
[[ "$(as_user systemctl --user show -P MainPID nexus-services.service)" == "$pid" ]] ||
    fail "The upgrade stopped nexus-services."
[[ "$(wc -l </run/update-grub)" == 1 ]] || fail "update-grub did not run once."
[[ "$(systemctl show -P NeedDaemonReload nexus-recovery.service)" == no ]] || fail "systemd has an old unit."

step "Removing"
apt_get remove nexus-services nexus-recovery
[[ ! -e "/proc/$pid" ]] || fail "nexus-services still runs."
! as_user busctl --user --quiet status "$NAME" 2>/dev/null || fail "$NAME is still on the bus."
[[ "$(systemctl show -P LoadState nexus-recovery.service)" == not-found ]] || fail "systemd still knows the unit."
[[ -x /etc/grub.d/15_nexus-recovery && -f /etc/nexus/recovery.conf ]] || fail "Settings were lost."
# The hook of APT is still there and must not disturb.
apt_get install --reinstall pci.ids

step "Purging"
apt_get purge nexus-services nexus-recovery
[[ "$(wc -l </run/update-grub)" == 2 ]] || fail "update-grub did not run after the purge."
left="$(find / -xdev \( -path /proc -o -path /workspace -o -path /packages -o -path /sys \) -prune -o \
    \( -name '*nexus*' -o -name '*Nexus*' \) -print | grep -v '^/var/lib/systemd\|^/var/log' || true)"
[[ -z "$left" ]] || fail "Left behind: $left"
