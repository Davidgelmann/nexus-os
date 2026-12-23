#!/usr/bin/env bash
# Starts nexus-shell as a Wayland client of a real, headless KWin compositor
# and passes only if the program shows its first frame there.
#
# Usage: tests/integration/kwin-startup.sh PATH_TO_NEXUS_SHELL
set -euo pipefail

if [[ $# -ne 1 || ! -x $1 ]]; then
    echo "usage: $0 PATH_TO_NEXUS_SHELL" >&2
    exit 2
fi
shell_binary="$(realpath -- "$1")"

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
# Software rendering keeps the test independent of the machine's GPU.
export LIBGL_ALWAYS_SOFTWARE=1
export QT_QUICK_BACKEND=software

# KWin runs the client itself. The client records its result in a file because
# KWin's own exit code does not reliably carry it.
cat >"$work_dir/client.sh" <<'CLIENT'
#!/usr/bin/env bash
QT_QPA_PLATFORM=wayland timeout 20 "$SHELL_BINARY" --check-startup >"$RESULT_DIR/output" 2>&1
echo "$?" >"$RESULT_DIR/status"
CLIENT
chmod +x "$work_dir/client.sh"

export SHELL_BINARY="$shell_binary" RESULT_DIR="$work_dir"
timeout 40 dbus-run-session -- kwin_wayland --virtual --width 1280 --height 800 \
    --socket nexus-test-0 --exit-with-session "$work_dir/client.sh" >"$work_dir/kwin.log" 2>&1 || true

if [[ -f "$work_dir/status" && "$(<"$work_dir/status")" == 0 ]] &&
    grep -q 'first frame shown on platform wayland' "$work_dir/output"; then
    echo "nexus-shell started under $(kwin_wayland --version)"
    exit 0
fi

echo "nexus-shell did not start under KWin" >&2
for log in output kwin.log; do
    echo "--- $log" >&2
    cat -- "$work_dir/$log" >&2 2>/dev/null || true
done
exit 1
