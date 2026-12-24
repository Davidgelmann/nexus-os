#!/usr/bin/env bash
# Runs a test script in a real KWin Wayland session with the built NEXUS
# components. KWin runs nested in an invisible X server, so this works on
# machines without a GPU, and mouse, keyboard and pictures come from there.
# Without a GPU, KWin does not blur. Everything else is real.
#
# Usage: tests/integration/session.sh SCRIPT [ARGUMENT]...
#
# SCRIPT is sourced by Bash with tests/integration/session-lib.sh loaded. Its
# exit code is the result. Pictures and logs go to build/session/NAME.
#
# Environment: NEXUS_BUILD_DIR (default build/dev), NEXUS_SESSION_SIZE
# (default 1280x800).
set -euo pipefail

[[ $# -ge 1 && -f $1 ]] || { echo "usage: $0 SCRIPT [ARGUMENT]..." >&2 && exit 2; }
for tool in Xvfb kwin_wayland dbus-run-session xdotool import cmake; do
    command -v "$tool" >/dev/null || { echo "missing command: $tool" >&2 && exit 3; }
done

here="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
repo="$(cd -- "$here/../.." && pwd)"
script="$(realpath -- "$1")"
shift
name="$(basename -- "$script" .sh)"
build_dir="$(realpath -- "${NEXUS_BUILD_DIR:-$repo/build/dev}")"
size="${NEXUS_SESSION_SIZE:-1280x800}"

export NEXUS_SESSION_OUTPUT="$repo/build/session/$name"
rm -rf -- "$NEXUS_SESSION_OUTPUT"
mkdir -p -- "$NEXUS_SESSION_OUTPUT"

work_dir="$(mktemp -d)"
x_pid=''
# shellcheck disable=SC2329 # The trap below calls it.
cleanup() {
    [[ -z "$x_pid" ]] || kill "$x_pid" 2>/dev/null || true
    rm -rf -- "$work_dir" 2>/dev/null || true
}
trap cleanup EXIT
mkdir -m 700 -- "$work_dir/runtime"
mkdir -p -- "$work_dir/home" "$work_dir/config" "$work_dir/cache" "$work_dir/data" "$work_dir/state"

# KWin checks the absolute program path in the desktop files, so install a copy
# and point the files there.
prefix="$work_dir/prefix"
cmake --install "$build_dir" --prefix "$prefix" >"$NEXUS_SESSION_OUTPUT/install.log"
sed -i -E "s|^Exec=/.*/bin/|Exec=$prefix/bin/|" "$prefix"/share/applications/*.desktop

export HOME="$work_dir/home" XDG_RUNTIME_DIR="$work_dir/runtime" XDG_CONFIG_HOME="$work_dir/config"
export XDG_CACHE_HOME="$work_dir/cache" XDG_DATA_HOME="$work_dir/data" XDG_STATE_HOME="$work_dir/state"
export XDG_DATA_DIRS="$prefix/share:/usr/local/share:/usr/share" PATH="$prefix/bin:$PATH"
export XDG_CURRENT_DESKTOP=KDE XDG_SESSION_TYPE=wayland
export LIBGL_ALWAYS_SOFTWARE=1 QT_FORCE_STDERR_LOGGING=1
cat >"$XDG_CONFIG_HOME/kdeglobals" <<'CONFIG'
[Icons]
Theme=breeze
CONFIG
# KDE only knows the applications that a menu contains, and KWin looks for the
# programs it trusts among those. The desktop brings this file, the container
# has none.
mkdir -p -- "$XDG_CONFIG_HOME/menus"
cat >"$XDG_CONFIG_HOME/menus/applications.menu" <<'MENU'
<!DOCTYPE Menu PUBLIC "-//freedesktop//DTD Menu 1.0//EN" "http://www.freedesktop.org/standards/menu-spec/1.0/menu.dtd">
<Menu>
  <Name>Applications</Name>
  <DefaultAppDirs/>
  <DefaultDirectoryDirs/>
  <Include><All/></Include>
</Menu>
MENU

# The server picks a free display number itself.
exec 3>"$work_dir/display"
Xvfb -displayfd 3 -screen 0 "${size}x24" -nolisten tcp >"$NEXUS_SESSION_OUTPUT/xvfb.log" 2>&1 &
x_pid=$!
exec 3>&-
for ((try = 0; try < 50; try++)); do
    [[ -s "$work_dir/display" ]] && break
    sleep 0.1
done
[[ -s "$work_dir/display" ]] || { echo "Xvfb did not start" >&2 && exit 1; }
NEXUS_X_DISPLAY=":$(<"$work_dir/display")"
export NEXUS_X_DISPLAY

cat >"$work_dir/client.sh" <<'CLIENT'
#!/usr/bin/env bash
set -euo pipefail
trap 'echo "$?" >"$NEXUS_STATUS_FILE"; stop_components' EXIT
# Qt reads KDE's icon theme setting only in such a session. KWin itself crashes
# with it here, because the container lacks Plasma's integration plugin.
export KDE_SESSION_VERSION=6
source "$NEXUS_SESSION_LIB"
source "$NEXUS_TEST_SCRIPT" "$@"
CLIENT
chmod +x "$work_dir/client.sh"
export NEXUS_SESSION_LIB="$here/session-lib.sh" NEXUS_TEST_SCRIPT="$script" NEXUS_STATUS_FILE="$work_dir/status"
export NEXUS_REPO="$repo"

client="$work_dir/client.sh"
[[ $# -eq 0 ]] || client="$client $*"
timeout "${NEXUS_SESSION_TIMEOUT:-120}" dbus-run-session -- kwin_wayland --x11-display "$NEXUS_X_DISPLAY" \
    --width "${size%x*}" --height "${size#*x}" --no-lockscreen --socket "nexus-$$" \
    --exit-with-session "$client" >"$NEXUS_SESSION_OUTPUT/kwin.log" 2>&1 || echo "KWin ended with code $?" >>"$NEXUS_SESSION_OUTPUT/kwin.log"

status="$(cat -- "$work_dir/status" 2>/dev/null || echo 1)"
if [[ "$status" == 0 ]]; then
    echo "$name passed in a session of $(kwin_wayland --version)"
else
    echo "$name failed. Logs and pictures: ${NEXUS_SESSION_OUTPUT#"$repo"/}" >&2
    tail -n 40 -- "$NEXUS_SESSION_OUTPUT/kwin.log" >&2
fi
exit "$status"
