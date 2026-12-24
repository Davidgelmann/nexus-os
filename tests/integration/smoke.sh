#!/usr/bin/env bash
# All components together: they start, sit in the right place, survive the
# crash of one of them, and run only once each.
# shellcheck source=tests/integration/session-lib.sh
source "$NEXUS_REPO/tests/integration/session-lib.sh"

components=(background panel dock launcher notifications)
size="${NEXUS_SESSION_SIZE:-1280x800}"
width="${size%x*}" height="${size#*x}"

declare -A pids
for name in "${components[@]}"; do
    start "$name" || fail "nexus-$name did not start"
    pids[$name]="${component_pids[-1]}"
done

# window NAME: "layer x y width height" of the first window of nexus-NAME.
window() { windows | awk -F'|' -v class="nexus-$1" '$2 == class && !found++ { print $1, $4, $5, $6, $7 }'; }
has_window() { [[ -n "$(window "$1")" ]]; }

check_positions() {
    local layer background_layer x y w h
    for name in background panel dock; do
        wait_for 10 has_window "$name" || fail "nexus-$name shows no window"
    done
    read -r background_layer x y w h <<<"$(window background)"
    [[ "$x $y $w $h" == "0 0 $width $height" ]] || fail "the background is at $x,$y with $w x $h"

    read -r layer x y w h <<<"$(window panel)"
    ((layer > background_layer)) || fail "the panel is on layer $layer"
    ((y >= 0 && y + h < height / 4)) || fail "the panel is not at the top: y $y, height $h"

    # The dock's window may be larger than the dock, for its shadow and menus.
    read -r layer x y w h <<<"$(window dock)"
    ((layer > background_layer)) || fail "the dock is on layer $layer"
    ((y + h > height - 40 && y + h <= height + 1)) || fail "the dock is not at the bottom: y $y, height $h"
}

check_running() {
    for name in "${components[@]}"; do
        kill -0 "${pids[$name]}" 2>/dev/null || fail "nexus-$name ended"
        component_answers "$name" || fail "nexus-$name does not answer on D-Bus"
    done
}
component_answers() {
    timeout 5 gdbus call --session --dest "io.github.davidgelmann.NexusShell.${1^}" \
        --object-path /io/github/davidgelmann/NexusShell \
        --method io.github.davidgelmann.NexusShell.Component.Status >/dev/null
}

check_positions
check_running
if windows | grep -E '^[0-9]+\|nexus-(background|panel|dock)\|.*\|true\|false$'; then fail "a permanent surface has the focus"; fi
sleep 1
picture desktop

component launcher Toggle
wait_for 5 has_window launcher || fail "the launcher did not open"
[[ "$(window launcher | cut -d' ' -f1)" -gt "$(window panel | cut -d' ' -f1)" ]] || fail "the launcher is below the panel"
sleep 0.5
picture launcher
component launcher Toggle
launcher_closed() { ! has_window launcher; }
wait_for 5 launcher_closed || fail "the launcher did not close"

# A second copy must leave the first one alone.
for name in "${components[@]}"; do
    if timeout 10 "nexus-$name" >"$NEXUS_SESSION_OUTPUT/second-$name.log" 2>&1; then
        fail "a second nexus-$name started"
    elif [[ $? == 124 ]]; then
        fail "a second nexus-$name kept running"
    fi
    grep -q 'already running' "$NEXUS_SESSION_OUTPUT/second-$name.log" || fail "a second nexus-$name gave no reason"
done
check_running

# One crash does not touch the others, and the component can come back.
kill -KILL "${pids[panel]}"
panel_gone() { ! component_answers panel && ! has_window panel; }
wait_for 5 panel_gone || fail "the panel is still there after a crash"
for name in background dock launcher notifications; do
    component_answers "$name" || fail "the crash of the panel took nexus-$name down"
done
start panel || fail "the panel did not start again"
pids[panel]="${component_pids[-1]}"
check_positions
check_running
picture restarted
