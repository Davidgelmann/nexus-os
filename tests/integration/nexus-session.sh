#!/usr/bin/env bash
# Logs in to Plasma, to NEXUS and to Plasma again with the real systemd units,
# KWin and Plasma services, and checks which components run in each session.
#
# Usage: tests/integration/nexus-session.sh
#
# It creates a user and starts sessions, so run it as root in a virtual machine
# or container that you can throw away. That machine must have booted systemd
# and have plasma-workspace, plasma-session-wayland, Xvfb and NEXUS installed.
# desktop/nexus-session/README.md tells how to make one. KWin runs
# nested in Xvfb, because such machines often have no graphics card.
#
# Exit codes: 0 passed, 1 failed, 2 usage, 3 the machine is not suitable.
set -euo pipefail

if [[ $# -ne 0 || "$(id -u)" != 0 ]]; then
    echo "usage: $0, as root in a machine that you can throw away" >&2
    exit 2
fi
for tool in startplasma-wayland kwin_wayland nexus-session systemd-analyze Xvfb import runuser; do
    command -v "$tool" >/dev/null || { echo "missing command: $tool" >&2 && exit 3; }
done
[[ -d /run/systemd/system ]] || { echo "this machine was not booted with systemd" >&2 && exit 3; }

readonly USER_NAME=nexustest X_DISPLAY=:77
readonly COMPONENTS=(background panel dock launcher notifications)
output="${NEXUS_SESSION_OUTPUT:-/tmp/nexus-session-test}"
mkdir -p -- "$output"

id "$USER_NAME" >/dev/null 2>&1 || useradd --create-home --shell /bin/bash "$USER_NAME"
user_id="$(id -u "$USER_NAME")"
user_home="$(getent passwd "$USER_NAME" | cut -d: -f6)"
x_pid=''
cleanup() {
    systemctl stop "user@$user_id" 2>/dev/null || true
    [[ -z "$x_pid" ]] || kill "$x_pid" 2>/dev/null || true
}
trap cleanup EXIT

fail() {
    echo "FAILED: $*" >&2
    journalctl --no-pager "_UID=$user_id" >"$output/journal.log" 2>&1 || true
    as_user systemctl --user list-units --all --no-pager >"$output/units.log" 2>&1 || true
    echo "Logs and pictures: $output" >&2
    exit 1
}
step() { echo "ok: $*"; }

as_user() {
    runuser -u "$USER_NAME" -- env -i HOME="$user_home" USER="$USER_NAME" LANG=C.UTF-8 \
        PATH=/usr/local/bin:/usr/bin:/bin XDG_RUNTIME_DIR="/run/user/$user_id" \
        DBUS_SESSION_BUS_ADDRESS="unix:path=/run/user/$user_id/bus" "$@"
}
wait_for() {
    local deadline=$((SECONDS + $1))
    shift
    until "$@" >/dev/null 2>&1; do
        ((SECONDS < deadline)) || { echo "timed out waiting for: $*" >&2 && return 1; }
        sleep 0.2
    done
}
is_active() { as_user systemctl --user --quiet is-active "$1"; }
is_inactive() { ! is_active "$1"; }
property() { as_user systemctl --user show --value --property "$2" "$1"; }
picture() { DISPLAY="$X_DISPLAY" import -window root "$output/$1.png"; }
# Plasma's own default is not written to this file, so it gives an empty text.
color_scheme() { sed -n 's/^ColorScheme=//p' "$user_home/.config/kdeglobals" 2>/dev/null || true; }
has_scheme() { [[ "$(color_scheme)" == "$1" ]]; }

# login COMMAND: what the login screen does for the user's session.
login() {
    as_user env DISPLAY="$X_DISPLAY" XDG_SESSION_TYPE=wayland LIBGL_ALWAYS_SOFTWARE=1 "$@" \
        >"$output/$(basename -- "$1").log" 2>&1 &
    login_pid=$!
    wait_for 60 is_active plasma-workspace.target || fail "$1 did not start the session"
}
# is-active also says no while a unit is still stopping.
has_ended() { [[ "$(property "$1" ActiveState)" == @(inactive|failed) ]]; }
logout() {
    as_user systemctl --user stop graphical-session.target plasma-kwin_wayland.service
    wait_for 40 is_inactive plasma-workspace.target || fail "the session did not stop"
    wait_for 20 has_ended nexus-session-state.service || fail "nexus-session-state did not finish"
    wait "$login_pid" || true
}

export NO_AT_BRIDGE=1
Xvfb "$X_DISPLAY" -screen 0 1280x800x24 -nolisten tcp >"$output/xvfb.log" 2>&1 &
x_pid=$!
# Otherwise logind stops the user's systemd when no login is open for a moment.
loginctl enable-linger "$USER_NAME"
systemctl start "user@$user_id"
wait_for 20 test -S "/run/user/$user_id/bus"

units=()
for name in "${COMPONENTS[@]}" theme-sync session-state; do
    units+=("nexus-$name.service")
done
# Not for plasma-workspace.target: this starts it without the units of the login
# before it, and then even Plasma's own units wait for each other. The journal
# shows below whether the real start has such a problem.
as_user systemd-analyze --user verify nexus-shell.target nexus-session-recover.service "${units[@]}" plasma-plasmashell.service \
    >"$output/verify.log" 2>&1 || fail "systemd-analyze verify: $(<"$output/verify.log")"
! grep -i nexus "$output/verify.log" || fail "systemd-analyze reports a problem in a NEXUS unit"
step "systemd accepts the units"

check_plasma() {
    wait_for 40 is_active plasma-plasmashell.service || fail "plasmashell does not run in the Plasma session"
    local unit
    for unit in nexus-shell.target "${units[@]}"; do
        is_inactive "$unit" || fail "$unit runs in the Plasma session"
    done
    ! pgrep -u "$USER_NAME" '^nexus-' || fail "a NEXUS program runs in the Plasma session"
}

login startplasma-wayland
check_plasma
wait_for 20 grep -q '^\[plasmashell\]' "$user_home/.config/kglobalshortcutsrc" || fail "plasmashell stored no shortcuts"
sleep 3
picture plasma-before
logout
step "Plasma runs plasmashell and nothing from NEXUS"
scheme_before="$(color_scheme)"
shortcuts_before="$(sed -n '/^\[plasmashell\]/,/^$/p' "$user_home/.config/kglobalshortcutsrc" | sort)"
grep -q 'activate application launcher=Meta' <<<"$shortcuts_before" || fail "plasmashell did not have the Meta key"

login nexus-session
for unit in nexus-shell.target "${units[@]}"; do
    wait_for 30 is_active "$unit" || fail "$unit does not run in the NEXUS session"
done
is_active plasma-kwin_wayland.service || fail "KWin does not run"
is_inactive plasma-plasmashell.service || fail "plasmashell runs in the NEXUS session"
[[ "$(property plasma-plasmashell.service ConditionResult)" == no ]] || fail "plasmashell was not skipped by its condition"
! pgrep -u "$USER_NAME" -x plasmashell || fail "something else started plasmashell"
! pgrep -u "$USER_NAME" ksplashqml || fail "the splash screen covers the session"
! journalctl --no-pager "_UID=$user_id" | grep 'nexus-.*ordering cycle' || fail "the units wait for each other"
sleep 3
picture nexus
step "NEXUS runs all components and no plasmashell"

as_user systemctl --user show-environment >"$output/environment.log"
grep -qx 'XDG_SESSION_DESKTOP=NEXUS' "$output/environment.log" || fail "systemd does not know the session name"
grep -q '^XDG_CONFIG_DIRS=.*/nexus-os/config' "$output/environment.log" || fail "the NEXUS defaults are not in use"
as_user gdbus call --session --dest org.kde.KWin --object-path /KWin --method org.kde.KWin.supportInformation \
    >"$output/kwin-support.log"
grep -q 'font: Inter' "$output/kwin-support.log" || fail "KWin does not use the NEXUS defaults"
! grep -q '^\[plasmashell\]' "$user_home/.config/kglobalshortcutsrc" || fail "plasmashell still owns the Meta key"
step "the environment, the defaults and the free Meta key are there"

# A program started from a component must be able to gain rights, as sudo does.
for name in "${COMPONENTS[@]}"; do
    pid="$(property "nexus-$name.service" MainPID)"
    grep -qx 'NoNewPrivs:[[:space:]]*0' "/proc/$pid/status" || fail "nexus-$name blocks sudo in started programs"
done

wait_for 10 has_scheme NexusLight || fail "Plasma applications have the colours $(color_scheme)"
as_user mkdir -p "$user_home/.config/nexus-os"
as_user tee "$user_home/.config/nexus-os/nexus-shell.conf" <<<$'[appearance]\ncolorMode=Dark' >/dev/null
wait_for 10 has_scheme NexusDark || fail "Plasma applications do not follow the dark mode"
sleep 2
picture nexus-dark
step "Plasma applications follow the colour mode"

for name in "${COMPONENTS[@]}"; do
    pid="$(property "nexus-$name.service" MainPID)"
    kill -KILL "$pid"
    restarted() { [[ "$(property "nexus-$name.service" MainPID)" != "$pid" ]] && is_active "nexus-$name.service"; }
    wait_for 15 restarted || fail "nexus-$name did not come back after a crash"
done
[[ "$(property nexus-panel.service NRestarts)" == 1 ]] || fail "the panel restarted more than once"
step "each component comes back after a crash"

logout
for unit in "${units[@]}"; do
    is_inactive "$unit" || fail "$unit runs after the session"
done
has_scheme "${scheme_before:-BreezeLight}" || fail "the colours are $(color_scheme) instead of $scheme_before"
shortcuts_after="$(sed -n '/^\[plasmashell\]/,/^$/p' "$user_home/.config/kglobalshortcutsrc" | sort)"
[[ "$shortcuts_after" == "$shortcuts_before" ]] ||
    fail "Plasma's shortcuts changed: $(diff <(echo "$shortcuts_before") <(echo "$shortcuts_after"))"
step "logging out gives colours and shortcuts back to Plasma"

# As after a power cut: nothing of NEXUS had time to give the settings back.
login nexus-session
wait_for 30 is_active nexus-session-state.service || fail "nexus-session-state does not run in the second session"
state="$user_home/.local/state/nexus-os"
[[ -e "$state/session-active" ]] || fail "the running session is not marked"
cp -a -- "$state" "$output/state"
cp -a -- "$user_home/.config/kdeglobals" "$user_home/.config/kglobalshortcutsrc" "$output/"
logout
rm -rf -- "$state"
cp -a -- "$output/state" "$state"
cp -a -- "$output/kdeglobals" "$output/kglobalshortcutsrc" "$user_home/.config/"
rm -rf -- "$output/state"

# As after a crash of the login: the old session name is still in systemd.
as_user systemctl --user set-environment XDG_SESSION_DESKTOP=NEXUS
login startplasma-wayland
check_plasma
[[ ! -e "$state/session-active" ]] || fail "the Plasma session did not finish what NEXUS left"
has_scheme "${scheme_before:-BreezeLight}" || fail "a crash of NEXUS leaves the colours $(color_scheme)"
grep -q 'activate application launcher=Meta' "$user_home/.config/kglobalshortcutsrc" ||
    fail "a crash of NEXUS leaves plasmashell without the Meta key"
sleep 3
picture plasma-after
logout
step "Plasma works as before, also when NEXUS did not end properly"
