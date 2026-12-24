#!/usr/bin/env bash
# Uses the launcher as a person does: opens it, searches, starts programs and
# keeps one in the dock. Pass "Dark" to take the pictures in dark mode.
set -euo pipefail

mode="${1:-Light}"
menus="$XDG_CONFIG_HOME/menus"
applications="$XDG_DATA_HOME/applications"
usage="$XDG_STATE_HOME/nexus-os/launcher-usage.json"
settings="$XDG_CONFIG_HOME/nexus-os/desktop.conf"
mkdir -p "$menus" "$applications" "$XDG_CONFIG_HOME/nexus-os"
printf '[appearance]\ncolorMode=%s\n' "$mode" >"$XDG_CONFIG_HOME/nexus-os/nexus-shell.conf"

# Qt takes the icon theme from KDE's settings only in a Plasma 6 session.
export KDE_SESSION_VERSION=6

# KDE's application database needs a menu. Plasma installs one, but the
# development container has no Plasma.
cat >"$menus/applications.menu" <<'MENU'
<!DOCTYPE Menu PUBLIC "-//freedesktop//DTD Menu 1.0//EN" "http://www.freedesktop.org/standards/menu-spec/1.0/menu.dtd">
<Menu><Name>Applications</Name><DefaultAppDirs/><Include><All/></Include></Menu>
MENU

# add_app ID NAME ICON CATEGORIES [GENERIC_NAME] [EXEC]: a desktop file for the test.
add_app() {
    printf '%s\n' '[Desktop Entry]' Type=Application "Name=$2" "Icon=$3" "Categories=$4" "GenericName=${5:-}" \
        "Exec=${6:-foot --title=$1}" >"$applications/$1.desktop"
}
add_app org.kde.ark Ark ark 'Utility;' 'Archiving Tool'
add_app org.kde.dolphin Dolphin system-file-manager 'System;' 'File Manager'
add_app org.kde.elisa Elisa elisa 'AudioVideo;' 'Music Player'
add_app org.kde.falkon Falkon falkon 'Network;' 'Web Browser'
add_app org.kde.gwenview Gwenview gwenview 'Graphics;' 'Image Viewer'
add_app org.kde.kate Kate kate 'Utility;' 'Advanced Text Editor'
add_app org.kde.kdenlive Kdenlive kdenlive 'AudioVideo;' 'Video Editor'
add_app org.kde.kdevelop KDevelop kdevelop 'Development;' 'Development Environment'
add_app org.kde.kcalc KCalc kcalc 'Utility;' 'Scientific Calculator'
add_app org.kde.kmahjongg KMahjongg kmahjongg 'Game;' 'Mahjongg Solitaire'
add_app org.kde.kmail KMail kmail 'Network;' 'Mail Client'
add_app org.kde.kolourpaint KolourPaint kolourpaint 'Graphics;' 'Paint Program'
add_app org.kde.konversation Konversation konversation 'Network;' 'Chat'
add_app org.kde.korganizer KOrganizer korganizer 'Office;' 'Personal Organizer'
add_app org.kde.kpat KPatience kpat 'Game;' 'Card Game'
add_app org.kde.krita 'A picture editor with an unusually long name that never ends' showfoto 'Graphics;'
add_app org.kde.kstars KStars kstars 'Education;' 'Desktop Planetarium'
add_app org.kde.okular Okular okular 'Office;' 'Document Viewer'
add_app org.kde.spectacle Spectacle spectacle 'Utility;' 'Screenshot Capture Utility'
add_app broken 'Broken program' '' 'Utility;' '' /nonexistent/program
add_app hidden 'Hidden program' '' 'Utility;'
echo NoDisplay=true >>"$applications/hidden.desktop"
add_app elsewhere 'Elsewhere program' '' 'Utility;'
echo 'OnlyShowIn=GNOME;' >>"$applications/elsewhere.desktop"
cat >>"$applications/org.kde.okular.desktop" <<'ACTIONS'
Actions=new;

[Desktop Action new]
Name=New window
Exec=foot --title=okular-new-window
ACTIONS
kbuildsycoca6 --noincremental 2>/dev/null

is_open() { x_status | grep -q "'open': <true>"; }
is_closed() { x_status | grep -q "'open': <false>" && ! windows | grep -q '|nexus-launcher|'; }
x_status() {
    gdbus call --session --dest io.github.davidgelmann.NexusShell.Launcher \
        --object-path /io/github/davidgelmann/NexusShell \
        --method io.github.davidgelmann.NexusShell.Component.Status
}
has_window() { windows | grep -q "|$1|"; }
has_title() { windows | grep -q "|foot|$1|"; }
has_focus() { windows | grep -q '|nexus-launcher|.*|true|false$'; }
open_launcher() {
    component launcher Show
    wait_for 5 is_open || fail "Show does not open the launcher"
    sleep 0.6
}
# Other sessions may run on this machine, so this only ends windows of its own.
close_window() {
    local pid
    for pid in $(pgrep -x foot); do
        ! grep -qzxF "XDG_RUNTIME_DIR=$XDG_RUNTIME_DIR" "/proc/$pid/environ" || kill "$pid"
    done
    wait_for 5 no_foot
}
no_foot() { ! has_window foot; }

read -r width height < <(x xdotool getdisplaygeometry)
card_width=$((width - 32 < 760 ? width - 32 : 760))
card_height=$((height - 32 < 560 ? height - 32 : 560))
left=$(((width - card_width) / 2))
top=$(((height - card_height) / 2))

start launcher
sleep 1
is_closed || fail "the launcher is visible after its start"

echo "== D-Bus"
component launcher Toggle
wait_for 5 is_open || fail "Toggle does not open the launcher"
wait_for 5 has_focus || fail "the launcher does not have the keyboard"
sleep 0.6
picture open
component launcher Toggle
wait_for 5 is_closed || fail "Toggle does not close the launcher"
open_launcher
component launcher Hide
wait_for 5 is_closed || fail "Hide does not close the launcher"

echo "== global shortcuts"
for shortcut in Super_L super+space; do
    key "$shortcut"
    wait_for 5 is_open || fail "$shortcut does not open the launcher"
    sleep 0.5
    key "$shortcut"
    wait_for 5 is_closed || fail "$shortcut does not close the launcher"
done

echo "== Escape clears first and closes second"
key Super_L
wait_for 5 is_open
sleep 0.5
type_text okul
sleep 0.5
picture results
key Escape
sleep 0.5
is_open || fail "the first Escape closed the launcher"
picture cleared
key Escape
wait_for 5 is_closed || fail "the second Escape does not close the launcher"

echo "== a click beside the card closes, one on the card does not"
open_launcher
click $((left + card_width / 2)) $((top + card_height - 20))
sleep 0.5
is_open || fail "a click on the card closed the launcher"
click 5 5
wait_for 5 is_closed || fail "a click beside the card does not close the launcher"

echo "== search and start"
open_launcher
type_text foo
sleep 0.5
picture foo
key Return
wait_for 10 has_window foot || fail "Return does not start foot"
wait_for 5 is_closed || fail "the launcher stays open after a start"
[[ "$(stat -c %a "$usage")" == 600 ]] || fail "other users can read which programs are used"
grep -q '"foot"' "$usage" || fail "the start of foot was not counted"
close_window

echo "== keyboard in the grid"
open_launcher
key Down
key Right
key Down
sleep 0.5
picture grid-keyboard
type_text ks
sleep 0.5
picture typed-from-grid
key Return
wait_for 10 has_title org.kde.kstars || fail "typing in the grid does not search"
wait_for 5 is_closed
close_window

echo "== actions and dock"
open_launcher
type_text okular
sleep 0.4
key Menu
sleep 0.5
picture menu
key Down
key Return
wait_for 10 has_title okular-new-window || fail "the menu does not start a desktop file action"
wait_for 5 is_closed
close_window
open_launcher
type_text okular
sleep 0.4
click $((left + card_width / 2)) $((top + 120)) 3
sleep 0.4
key Down
key Down
key Return
wait_for 5 grep -q 'pinnedApps=.*org.kde.okular' "$settings" || fail "the application is not kept in the dock"
is_open || fail "keeping an application in the dock closed the launcher"
key Menu
sleep 0.4
key Escape
sleep 0.3
is_open || fail "Escape in the menu closed the launcher"
key Menu
sleep 0.4
key Down
key Down
key Return
sleep 0.5
if grep -q 'pinnedApps=.*org.kde.okular' "$settings"; then
    fail "the application stays in the dock"
fi
key Escape
key Escape
wait_for 5 is_closed

echo "== calculator"
open_launcher
type_text '12.5*(3+1)'
sleep 0.4
picture calculator
key Return
wait_for 5 is_closed
# shellcheck disable=SC2016 # The inner shell expands it.
foot --title=paste sh -c 'read -r line; echo "$line" >"$XDG_RUNTIME_DIR/pasted"' &
wait_for 10 has_title paste
sleep 0.5
key ctrl+shift+v
sleep 0.3
key Return
wait_for 5 grep -qx 50 "$XDG_RUNTIME_DIR/pasted" || fail "the result was not copied"
wait_for 5 no_foot

echo "== failure"
open_launcher
type_text 'broken p'
sleep 0.4
key Return
sleep 1.2
is_open || fail "a program that cannot start leaves no message"
picture failure
key Escape
key Escape
wait_for 5 is_closed

echo "== a new program appears without a restart"
add_app new.program 'Zebra program' kate 'Utility;'
sleep 2 # KDE looks at the folders at most every 1.5 seconds.
open_launcher
key Escape
wait_for 5 is_closed
open_launcher
type_text zebra
sleep 0.5
picture new-program
key Return
wait_for 10 has_title new.program || fail "a program that was installed later is not found"
wait_for 5 is_closed
close_window

echo "== categories and clearing"
open_launcher
key Tab
key Right
sleep 0.5
picture category
key Left
key Tab
key Tab
sleep 0.3
picture clear-focus
key Return
sleep 0.3
[[ ! -e "$usage" ]] || fail "the usage history cannot be cleared"
picture history-cleared
component launcher Hide
wait_for 5 is_closed

if grep -E 'TypeError|ReferenceError|Binding loop|Unable to assign|qml:' "$NEXUS_SESSION_OUTPUT/launcher.log"; then
    fail "the interface logged errors"
fi

# Last, because the settings write to the log of the launcher.
echo "== settings"
open_launcher
sleep 0.6
click 966 647
settings_window() { windows | grep -q '|io.github.davidgelmann.NexusSettings|'; }
wait_for 20 settings_window || fail "the button did not open the NEXUS settings"
wait_for 5 is_closed || fail "the launcher stayed open over the settings"
