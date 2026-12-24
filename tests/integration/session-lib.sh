#!/usr/bin/env bash
# Helpers for scripts run by tests/integration/session.sh. Coordinates are
# pixels of the KWin screen. Output of the script goes to kwin.log.

component_pids=()

# start NAME: starts nexus-NAME and waits until its D-Bus name is there.
start() {
    local service="io.github.davidgelmann.NexusShell.${1^}"
    "nexus-$1" >"$NEXUS_SESSION_OUTPUT/$1.log" 2>&1 &
    component_pids+=("$!")
    wait_for 10 gdbus call --session --dest "$service" --object-path /io/github/davidgelmann/NexusShell \
        --method io.github.davidgelmann.NexusShell.Component.Status
}

stop_components() {
    [[ ${#component_pids[@]} -eq 0 ]] || kill "${component_pids[@]}" 2>/dev/null || true
}

# component NAME METHOD [VIEW]: calls Toggle, Show or Hide, as other parts do.
component() {
    local arguments=()
    [[ "$2" == Hide ]] || arguments=("${3:-}")
    gdbus call --session --dest "io.github.davidgelmann.NexusShell.${1^}" \
        --object-path /io/github/davidgelmann/NexusShell \
        --method "io.github.davidgelmann.NexusShell.Component.$2" "${arguments[@]}" >/dev/null
}

# wait_for SECONDS COMMAND...: repeats COMMAND until it succeeds.
wait_for() {
    local deadline=$((SECONDS + $1))
    shift
    until "$@" >/dev/null 2>&1; do
        ((SECONDS < deadline)) || { echo "timed out waiting for: $*" >&2 && return 1; }
        sleep 0.1
    done
}

x() { DISPLAY="$NEXUS_X_DISPLAY" "$@"; }
move() { x xdotool mousemove "$1" "$2" && sleep 0.1; }
click() { x xdotool mousemove "$1" "$2" && sleep 0.1 && x xdotool click "${3:-1}"; }
# key NAME: an X key name such as Escape, Return, Super_L or ctrl+a.
key() { x xdotool key -- "$1"; }
type_text() { x xdotool type --delay 30 -- "$1"; }

# picture NAME: saves the whole screen as build/session/SCRIPT/NAME.png.
picture() { x import -window root "$NEXUS_SESSION_OUTPUT/$1.png"; }

# windows: one line for each window that KWin manages: layer, class, title and
# geometry. Read through KWin's scripting interface.
windows() {
    local script="$XDG_RUNTIME_DIR/windows.js" id marker="nexus-windows-$RANDOM$RANDOM"
    cat >"$script" <<SCRIPT
for (const w of workspace.windowList())
    print("$marker", [w.layer, w.resourceClass, w.caption, w.x, w.y, w.width, w.height, w.active, w.minimized].join("|"));
print("$marker", "end");
SCRIPT
    id="$(gdbus call --session --dest org.kde.KWin --object-path /Scripting \
        --method org.kde.kwin.Scripting.loadScript "$script" "$marker" | tr -dc '0-9-')"
    gdbus call --session --dest org.kde.KWin --object-path "/Scripting/Script$id" \
        --method org.kde.kwin.Script.run >/dev/null
    wait_for 5 grep -q "$marker end" "$NEXUS_SESSION_OUTPUT/kwin.log"
    gdbus call --session --dest org.kde.KWin --object-path /Scripting \
        --method org.kde.kwin.Scripting.unloadScript "$marker" >/dev/null
    sed -n "s/^.*$marker //p" "$NEXUS_SESSION_OUTPUT/kwin.log" | grep -vx end || true
}

fail() { echo "FAILED: $*" >&2 && exit 1; }
