#!/usr/bin/env bash
# Renders the interface with OpenGL under a real, headless KWin and checks that
# the glass shaders work. Mesa draws in software, so no GPU is needed. Pictures
# go to the build folder's screenshots/glass-*.png.
#
# Usage: tests/integration/glass-rendering.sh PATH_TO_TST_GLASSRENDERING [FRAMES]
#
#   FRAMES  also save this many frames, 16 ms apart, of each page change as
#           screenshots/frames/PAGE-NNN.png
set -euo pipefail

if [[ $# -lt 1 || $# -gt 2 || ! -x $1 || ! ${2:-0} =~ ^[0-9]{1,3}$ ]]; then
    echo "usage: $0 PATH_TO_TST_GLASSRENDERING [FRAMES]" >&2
    exit 2
fi
test_binary="$(realpath -- "$1")"
frames="${2:-0}"

for tool in kwin_wayland dbus-run-session timeout; do
    if ! command -v "$tool" >/dev/null; then
        echo "missing command: $tool" >&2
        exit 3
    fi
done

work_dir="$(mktemp -d)"
trap 'rm -rf -- "$work_dir"' EXIT
mkdir -m 700 -- "$work_dir/runtime"

export XDG_RUNTIME_DIR="$work_dir/runtime"
export XDG_CONFIG_HOME="$work_dir/config"
export XDG_CACHE_HOME="$work_dir/cache"
export LIBGL_ALWAYS_SOFTWARE=1
unset QT_QUICK_BACKEND

# KWin runs the client itself. The client records its result in a file because
# KWin's own exit code does not reliably carry it.
cat >"$work_dir/client.sh" <<'CLIENT'
#!/usr/bin/env bash
# The basic render loop leaves the animation clock to the test.
QT_QPA_PLATFORM=wayland QSG_RHI_BACKEND=opengl QSG_RENDER_LOOP=basic NEXUS_GLASS_FRAMES="$FRAMES" \
    timeout 100 "$TEST_BINARY" >"$RESULT_DIR/output" 2>&1
echo "$?" >"$RESULT_DIR/status"
CLIENT
chmod +x "$work_dir/client.sh"

export TEST_BINARY="$test_binary" FRAMES="$frames" RESULT_DIR="$work_dir"
timeout 110 dbus-run-session -- kwin_wayland --virtual --width 1280 --height 800 \
    --socket nexus-test-0 --exit-with-session "$work_dir/client.sh" >"$work_dir/kwin.log" 2>&1 || true

cat -- "$work_dir/output" 2>/dev/null || true
if [[ -f "$work_dir/status" && "$(<"$work_dir/status")" == 0 ]]; then
    exit 0
fi
echo "--- kwin.log" >&2
cat -- "$work_dir/kwin.log" >&2 2>/dev/null || true
echo "The glass rendering test failed" >&2
exit 1
