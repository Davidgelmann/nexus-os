#!/usr/bin/env bash
# Every NEXUS application starts in a real session, shows its window, keeps
# running and closes when asked. Leaves a picture of each one.
# shellcheck source=tests/integration/session-lib.sh
source "$NEXUS_REPO/tests/integration/session-lib.sh"

start background || fail "nexus-background did not start"

declare -A apps=(
    ["files"]=NexusFiles ["terminal"]=NexusTerminal ["settings"]=NexusSettings
    ["control-center"]=NexusControlCenter ["welcome"]=NexusWelcome
    ["store"]=NexusStore ["update-center"]=NexusUpdateCenter
)

# KWin finds the name and icon of a window through the desktop file.
is_active() {
    windows | awk -F'|' -v class="$1" '$2 ~ "^" class && $8 == "true" { found = 1 } END { exit !found }'
}

for app in files terminal settings control-center welcome store update-center; do
    id="io.github.davidgelmann.${apps[$app]}"
    "nexus-$app" >"$NEXUS_SESSION_OUTPUT/$app.log" 2>&1 &
    pid=$!
    component_pids+=("$pid")
    wait_for 15 is_active "(nexus-$app|$id)" || fail "nexus-$app shows no active window"
    sleep 2 # Animations and first readings end.
    picture "$app"
    ! grep "different thread" "$NEXUS_SESSION_OUTPUT/$app.log" || fail "nexus-$app mixes up its threads"
    kill -0 "$pid" 2>/dev/null || fail "nexus-$app ended early"
    # This session has no system services, which the applications have to cope with.
    ! grep -E "qml:[0-9]+|ReferenceError|TypeError|is not a type" "$NEXUS_SESSION_OUTPUT/$app.log" | grep -vE "QML (NexusService|ServiceClient):" ||
        fail "nexus-$app reports QML errors"

    # In the terminal, Ctrl+Q belongs to the program that runs in it.
    if [[ "$app" == terminal ]]; then
        type_text 'exit' && key Return
    else
        key ctrl+q
    fi
    wait_for 10 bash -c "! kill -0 $pid" || fail "nexus-$app does not close"
    code=0
    wait "$pid" || code=$?
    ((code == 0)) || fail "nexus-$app ended with code $code"
    echo "ok: nexus-$app"
done
