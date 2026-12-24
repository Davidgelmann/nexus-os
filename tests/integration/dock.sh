#!/usr/bin/env bash
# Drives the dock with a real mouse and keyboard next to real windows of foot.
# Sizes repeat those in DockBar.qml: 48 px icons, 8 px gaps and margins.
settings="$XDG_CONFIG_HOME/nexus-os/desktop.conf"
read -r width height < <(x xdotool getdisplaygeometry)
middle=$((width / 2))
icon=48
cell=56
body=68
margin=8
icon_y=$((height - margin - body + margin + icon / 2))

# set_dock KEY=VALUE...: replaces the dock settings, as another program does.
set_dock() {
    printf '%s\n' '[dock]' "$@" >"$settings.new"
    mv -- "$settings.new" "$settings"
}

# slot_x SLOT COUNT [SEPARATED]: centre of a slot, where 0 is the launcher.
slot_x() {
    local separator=$((${3:-0} * 16))
    echo $((middle - ($2 * cell - 8 + separator) / 2 + $1 * cell + icon / 2 + (${4:-0} * 16)))
}

# run_in_kwin CODE: runs JavaScript in KWin, where foot() lists the windows of
# foot in the order in which they were opened.
run_in_kwin() {
    local file="$XDG_RUNTIME_DIR/dock-test.js" name="dock-test-$RANDOM$RANDOM" id
    printf 'const foot = () => workspace.windowList().filter(w => w.resourceClass === "foot").sort((a, b) => a.pid - b.pid);\n%s\n' "$1" >"$file"
    id="$(gdbus call --session --dest org.kde.KWin --object-path /Scripting \
        --method org.kde.kwin.Scripting.loadScript "$file" "$name" | tr -dc '0-9-')"
    gdbus call --session --dest org.kde.KWin --object-path "/Scripting/Script$id" --method org.kde.kwin.Script.run >/dev/null
}

foot_windows() { windows | grep '|foot|' || true; }
foot_count() { foot_windows | grep -c . || true; }
is_count() { [[ "$(foot_count)" == "$1" ]]; }
is_geometry() { foot_windows | cut -d'|' -f4-7 | grep -qxF "$1"; }
is_state() { [[ "$(foot_windows | cut -d'|' -f8,9)" == "$1" ]]; }
is_pins() { grep -qx "pinnedApps=$1" "$settings"; }
park() { move "$middle" 200; }

# pixels COLOUR X Y WIDTH HEIGHT: how many pixels have about this colour.
pixels() {
    x import -window root -crop "$4x$5+$2+$3" +repage png:- |
        convert png:- -alpha off -fuzz 4% -fill black +opaque "#$1" -fuzz 0% -fill white +opaque black \
            -format '%[fx:round(mean*w*h)]' info:
}
accent=0B6E69
secondary=4D5B61
# Pixels of the indicator below the icon at X.
indicator() { pixels "$1" $(($2 - 24)) $((height - margin - 11)) 48 7; }
is_bar() { (($(indicator "$accent" "$1") >= 40)); }
is_dot() { (($(indicator "$secondary" "$1") >= 8 && $(indicator "$secondary" "$1") <= 24 && $(indicator "$accent" "$1") == 0)); }
is_blank() { (($(indicator "$secondary" "$1") == 0 && $(indicator "$accent" "$1") == 0)); }
is_dock_visible() { (($(pixels "$accent" $((middle - 100)) $((height - margin - body)) 200 "$body") > 60)); }
is_dock_hidden() { ! is_dock_visible; }
# The menu is a window as large as the screen.
menu_open() { windows | grep -q "|nexus-dock|.*|0|0|$width|$height|"; }
menu_closed() { ! menu_open; }

# Two more applications, so there is something to reorder.
mkdir -p "$XDG_DATA_HOME/applications" "$(dirname "$settings")"
for name in Notes Files; do
    printf '%s\n' '[Desktop Entry]' Type=Application "Name=$name" "Exec=foot --app-id=test.$name --title=$name %U" \
        "Icon=$([[ $name == Notes ]] && echo accessories-text-editor || echo system-file-manager)" \
        'Actions=Second;' '[Desktop Action Second]' "Name=Second $name" "Exec=foot --app-id=test.$name --title=Second" \
        >"$XDG_DATA_HOME/applications/test.$name.desktop"
done
printf '%s\n' '[appearance]' 'colorMode=Light' >"$(dirname "$settings")/nexus-shell.conf"
set_dock 'pinnedApps=foot, not-installed'
mkdir -p "$XDG_CONFIG_HOME/foot"
echo 'resize-by-cells=no' >"$XDG_CONFIG_HOME/foot/foot.ini"
start launcher
# The log of the protocol shows what the dock tells KWin.
WAYLAND_DEBUG=client start dock
wait_for 10 is_dock_visible || fail "the dock is not on the screen"
park

echo "step: a click on a pinned application starts it"
foot=$(slot_x 1 2)
is_blank "$foot" || fail "the indicator shows an application that does not run"
picture pinned
click "$foot" "$icon_y"
sleep 0.15
picture launching
wait_for 10 is_count 1 || fail "foot did not start"
wait_for 5 is_state 'true|false' || fail "the new window is not active"
park
wait_for 5 is_bar "$foot" || fail "the indicator does not show the active window"
picture running

grep -q "set_minimized_geometry(wl_surface.*, $((foot - icon / 2)), " "$NEXUS_SESSION_OUTPUT/dock.log" ||
    fail "KWin does not know the place of the icon for its animation"

echo "step: further clicks minimise and restore it"
click "$foot" "$icon_y"
wait_for 5 is_state 'false|true' || fail "the click did not minimise the window"
picture minimized
click "$foot" "$icon_y"
wait_for 5 is_state 'true|false' || fail "the click did not restore the window"
park

echo "step: a middle click opens a second window, and clicks go through both"
click "$foot" "$icon_y" 2
wait_for 10 is_count 2 || fail "the middle click opened no window"
park
sleep 0.6
(($(indicator "$accent" "$foot") > 48)) || fail "the indicator does not show two windows"
picture two-windows
active_window() { foot_windows | awk -F'|' '$8 == "true" { print $3 $4 $5 }'; }
run_in_kwin 'const w = foot(); w[0].frameGeometry = {x: 60, y: 60, width: 500, height: 300}; w[1].frameGeometry = {x: 600, y: 60, width: 500, height: 300};'
wait_for 5 is_geometry '60|60|500|300' || fail "KWin did not move the window"
before="$(active_window)"
is_other() { [[ -n "$(active_window)" && "$(active_window)" != "$before" ]]; }
click "$foot" "$icon_y"
wait_for 5 is_other || fail "a click on the group did not go to the next window"
before="$(active_window)"
x xdotool click 4
wait_for 5 is_other || fail "the wheel did not go to the next window"
park

echo "step: clicks beside the dock reach the window below"
run_in_kwin "const w = foot(); w[0].frameGeometry = {x: 0, y: $((height - 300)), width: $((middle - 80)), height: 300}; workspace.activeWindow = w[1];"
wait_for 5 is_geometry "0|$((height - 300))|$((middle - 80))|300" || fail "KWin did not move the window"
is_first_active() { foot_windows | grep -q '|0|'"$((height - 300))"'|.*|true|false'; }
is_first_active && fail "the window below is already active"
click $((middle - 100)) "$icon_y"
wait_for 5 is_first_active || fail "a click beside the dock did not reach the window below"
picture click-through

echo "step: maximised windows end above the dock"
run_in_kwin 'foot()[1].setMaximize(true, true);'
wait_for 5 is_geometry "0|0|$width|$((height - body - margin - 4))" || fail "a maximised window reaches under the dock"
picture maximized
run_in_kwin 'foot()[1].closeWindow();'
wait_for 5 is_count 1 || fail "the window did not close"

echo "step: the menu unpins and pins with the keyboard"
click "$foot" "$icon_y" 3
wait_for 5 menu_open || fail "the menu did not open"
sleep 0.4
picture menu
key Escape
wait_for 5 menu_closed || fail "Escape did not close the menu"
click "$foot" "$icon_y" 3
wait_for 5 menu_open || fail "the menu did not open again"
click 200 200
wait_for 5 menu_closed || fail "a click elsewhere did not close the menu"
# pick X N: opens the menu at X and chooses entry N.
pick() {
    click "$1" "$icon_y" 3
    wait_for 5 menu_open || fail "the menu did not open"
    sleep 0.3
    for ((i = 0; i < $2; i++)); do key Down; done
    key Return
    wait_for 5 menu_closed || fail "the menu stayed open"
}
pick "$foot" 3
wait_for 5 is_pins not-installed || fail "unpinning did not change the settings"
is_count 1 || fail "unpinning closed the window"
pick "$foot" 3
wait_for 5 is_pins 'not-installed, foot' || fail "pinning did not change the settings"
pick "$foot" 6
wait_for 5 is_count 0 || fail "the menu did not close the window"
park
wait_for 5 is_blank "$foot" || fail "the indicator stays after the last window"

echo "step: icons can be dragged to a new place"
set_dock 'pinnedApps=foot, not-installed, test.Notes, test.Files'
sleep 0.8
from=$(slot_x 1 4)
to=$(slot_x 3 4)
picture three
move "$from" "$icon_y"
x xdotool mousedown 1
for ((position = from; position < to; position += 8)); do x xdotool mousemove "$position" "$icon_y" && sleep 0.02; done
picture dragging
x xdotool mousemove "$to" "$icon_y"
sleep 0.2
x xdotool mouseup 1
wait_for 5 is_pins 'test.Notes, test.Files, foot, not-installed' || fail "the new order was not saved"
park

echo "step: Meta+3 starts the third application"
key super+3
wait_for 10 is_count 1 || fail "the shortcut did not start foot"

echo "step: the menu offers the actions of the application"
notes() { windows | grep -c '|test.Notes|Second|'; }
pick "$(slot_x 1 4)" 1
wait_for 10 notes || fail "the application's action did not start"
wait_for 5 is_bar "$(slot_x 1 4)" || fail "the indicator is not on the application that runs"
park
picture several

echo "step: a window that asks for attention is marked"
third=$(slot_x 3 4)
badge() { (($(pixels "$accent" $((third + 10)) $((icon_y - icon / 2 - 20)) 24 40) > 30)); }
badge && fail "the mark is there without a reason"
run_in_kwin 'foot()[0].demandsAttention = true;'
wait_for 5 badge || fail "the window that asks for attention is not marked"
picture attention
no_badge() { ! badge; }
click "$third" "$icon_y"
wait_for 5 no_badge || fail "the mark stays after the click"

echo "step: auto-hide"
set_dock 'pinnedApps=foot' autoHide=true
park
wait_for 5 is_dock_hidden || fail "the dock did not hide"
run_in_kwin 'foot()[0].setMaximize(true, true);'
wait_for 5 is_geometry "0|0|$width|$height" || fail "a hidden dock keeps space for itself"
picture hidden
move "$middle" $((height - 1))
wait_for 5 is_dock_visible || fail "the screen edge did not bring the dock back"
sleep 0.4
picture revealed
park
wait_for 5 is_dock_hidden || fail "the dock did not hide again"
