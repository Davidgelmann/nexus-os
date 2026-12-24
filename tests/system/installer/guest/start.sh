#!/usr/bin/env bash
# Runs as root in the live session of the virtual machine. Starts a virtual
# screen with the installer on it, lets driver.py operate it, sends the results
# to the host and switches the machine off. vmtest.py arranges the start.
#
# Environment: SCENARIO, the name of the scenario for driver.py.
set -uo pipefail
here="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
# This script powers the machine off, so it must never run anywhere else.
[[ "$(cat /sys/class/dmi/id/sys_vendor)" == QEMU && -e /dev/virtio-ports/nexus.results ]] || {
    echo "start.sh only runs inside the test virtual machine" >&2
    exit 1
}
export HOME=/root LANG=C.UTF-8 DISPLAY=:9 XDG_RUNTIME_DIR=/run/nexus-gui
export RESULTS=/run/nexus-results
exec >/dev/ttyS1 2>&1
echo "TEST-START $SCENARIO $(uname -r)"

mkdir -p "$XDG_RUNTIME_DIR" "$RESULTS"
chmod 700 "$XDG_RUNTIME_DIR"
tar -C / --keep-directory-symlink --skip-old-files -xf "$here/tools.tar"
ldconfig
/usr/lib/x86_64-linux-gnu/glib-2.0/glib-compile-schemas /usr/share/glib-2.0/schemas
systemctl reload dbus 2>/dev/null

Xvfb :9 -screen 0 1280x800x24 -fbdir "$RESULTS" -nolisten tcp &
for _ in {1..120}; do
    [[ -S /tmp/.X11-unix/X9 ]] && break
    sleep 1
done

lsblk -o NAME,SIZE,TYPE,FSTYPE,LABEL,PARTLABEL >"$RESULTS/lsblk-before.txt"
export QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1 QT_ACCESSIBILITY=1 NO_AT_BRIDGE=0
# There is no GPU, so the slideshow is drawn by the processor.
export QT_QUICK_BACKEND=software QT_QPA_PLATFORM=xcb
# shellcheck disable=SC2016 # expanded by the inner shell
dbus-run-session -- bash -c '
    openbox &
    /usr/libexec/at-spi-bus-launcher --launch-immediately &
    sleep 3
    calamares -D8 >"$RESULTS/calamares-stdout.log" 2>&1 &
    echo "$!" >"$RESULTS/calamares.pid"
    python3 -I "$1/driver.py" "$SCENARIO"
' bash "$here"
echo "TEST-DRIVER-EXIT $?"

lsblk -o NAME,SIZE,TYPE,FSTYPE,LABEL,PARTLABEL >"$RESULTS/lsblk-after.txt"
cp /root/.cache/calamares/session.log "$RESULTS/calamares.log"
dmesg >"$RESULTS/dmesg.txt"
rm -f "$RESULTS/Xvfb_screen0"
tar -C "$RESULTS" -czf /dev/virtio-ports/nexus.results .
sync
echo "TEST-RESULTS-SENT"
systemctl poweroff --force
