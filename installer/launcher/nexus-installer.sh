#!/usr/bin/env bash
# Starts the graphical installer in a NEXUS OS live session.
#
# Usage: nexus-installer [--check]
#
#   --check     only report whether the installer can start here
#   -h, --help  show this help
#
# Run it as the desktop user, not as root. polkit starts the root part.
#
# Exit codes: 0 success, 1 the installer failed, 2 usage, 3 missing program,
# 4 not a live session or no graphical session, 5 already running.
set -euo pipefail

readonly RUNNER=/usr/libexec/nexus-installer/run-as-root

print_help() { sed -n '2,/^set /{/^#/{s/^# \{0,1\}//;p}}' "$0"; }

# Prints a message, and shows it in a window when started from the desktop.
fail() {
    local code="$1" message="$2"
    printf 'nexus-installer: %s\n' "$message" >&2
    if [[ ! -t 2 && -n "${WAYLAND_DISPLAY:-}${DISPLAY:-}" ]] && command -v kdialog >/dev/null; then
        kdialog --title "NEXUS OS" --error "$message" || true
    fi
    exit "$code"
}

check_only=0
case "${1:-}" in
'') ;;
--check) check_only=1 ;;
-h | --help) print_help && exit 0 ;;
*) fail 2 "Unknown option: $1" ;;
esac
[[ $# -le 1 ]] || fail 2 "Too many arguments."

for program in pkexec calamares; do
    command -v "$program" >/dev/null || fail 3 "The program $program is missing."
done

[[ "$EUID" -ne 0 ]] || fail 2 "Start the installer as the desktop user, not as root."

[[ -r /cdrom/casper/filesystem.squashfs ]] ||
    fail 4 "The installer only works in a live session started from the NEXUS OS installation medium."

# pkexec gives the root part a clean environment. Only the address of the
# display crosses over, as an argument that the root part checks again.
if [[ -n "${WAYLAND_DISPLAY:-}" ]]; then
    socket="$WAYLAND_DISPLAY"
    [[ "$socket" == /* ]] || socket="${XDG_RUNTIME_DIR:-/run/user/$UID}/$socket"
    display=(--wayland "$socket")
elif [[ -n "${DISPLAY:-}" ]]; then
    # pkexec itself passes DISPLAY and XAUTHORITY on, as the policy allows it.
    display=(--x11)
else
    fail 4 "The installer needs a graphical session."
fi

if [[ "$check_only" == 1 ]]; then
    echo "The installer can start in this session."
    exit 0
fi

set +e
pkexec "$RUNNER" "${display[@]}"
status=$?
set -e
case "$status" in
0) ;;
4) fail 4 "The installer only works in a live session started from the NEXUS OS installation medium." ;;
5) fail 5 "The installer is already running." ;;
126) exit 1 ;; # the person closed the password window
127) fail 1 "Permission to run the installer was refused." ;;
*) fail 1 "The installer stopped with an error (code $status)." ;;
esac
