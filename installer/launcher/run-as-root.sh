#!/usr/bin/env bash
# Root part of nexus-installer. pkexec starts it, people do not.
#
# Usage: run-as-root --wayland SOCKET | --x11
#
# Exit codes: that of Calamares, or 2 usage, 4 not a live session,
# 5 already running, 6 display refused.
set -euo pipefail
export PATH=/usr/sbin:/usr/bin:/sbin:/bin
umask 022

fail() {
    local code="$1"
    shift
    printf 'nexus-installer: %s\n' "$*" >&2
    exit "$code"
}

[[ "$EUID" -eq 0 && "${PKEXEC_UID:-}" =~ ^[0-9]+$ ]] || fail 2 "Start this through nexus-installer."

# Checked again here, because the polkit rule lets the live user in without a
# password. Only root can create files in /cdrom.
[[ -f /cdrom/casper/filesystem.squashfs ]] || fail 4 "This is not a live session."

case "${1:-}" in
--wayland)
    [[ $# -eq 2 ]] || fail 2 "Wrong arguments."
    # Only a socket in the caller's own runtime folder, owned by the caller.
    socket="$(realpath -e -- "$2")" || fail 6 "There is no display at $2."
    [[ "$socket" == "/run/user/$PKEXEC_UID/"* && -S "$socket" &&
        "$(stat -c %u -- "$socket")" == "$PKEXEC_UID" ]] || fail 6 "The display $2 was refused."
    # Wayland accepts an absolute path, so root needs no access to the rest of
    # the person's session.
    export QT_QPA_PLATFORM=wayland WAYLAND_DISPLAY="$socket"
    unset DISPLAY XAUTHORITY
    ;;
--x11)
    [[ $# -eq 1 && -n "${DISPLAY:-}" ]] || fail 2 "Wrong arguments."
    export QT_QPA_PLATFORM=xcb
    ;;
*) fail 2 "Wrong arguments." ;;
esac

# A second installer could write to the same disk. The kernel drops the lock
# when the process ends, also after a crash.
exec 9>/run/nexus-installer.lock
flock --nonblock 9 || fail 5 "The installer is already running."

XDG_RUNTIME_DIR="$(mktemp -d /run/nexus-installer.XXXXXX)"
export XDG_RUNTIME_DIR
trap 'rm -rf -- "$XDG_RUNTIME_DIR"' EXIT

# The stylesheet expects Fusion and its light colours, not the desktop's theme.
export HOME=/root QT_STYLE_OVERRIDE=Fusion QT_QPA_PLATFORMTHEME=
# -D6 logs what each step does. The log is /root/.cache/calamares/session.log.
command=(calamares -D6)
# Going to sleep while files are copied would leave a half-installed disk.
if [[ -d /run/systemd/system ]] && command -v systemd-inhibit >/dev/null; then
    command=(systemd-inhibit --what=sleep:idle:handle-lid-switch --who="NEXUS OS installer" --why="Installing NEXUS OS" "${command[@]}")
fi
status=0
"${command[@]}" || status=$?
# Codes 4 and 5 have a meaning of their own here.
[[ "$status" != 4 && "$status" != 5 ]] || status=1
exit "$status"
