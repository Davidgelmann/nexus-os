#!/usr/bin/env bash
# Tests nexus-panel with real windows, virtual desktops, mouse and keyboard.
# Fake services stand in for the NEXUS system services and for an application
# with a tray item. An argument "Dark" uses dark mode for the pictures.
width="$(x xdotool getdisplaygeometry | cut -d' ' -f1)"
fakes="${NEXUS_BUILD_DIR:-$NEXUS_REPO/build/dev}/tests/unit/panel/panel-fakes"
mkdir -p "$XDG_CONFIG_HOME/nexus-os"
printf '[appearance]\ncolorMode=%s\n' "${1:-Light}" >"$XDG_CONFIG_HOME/nexus-os/nexus-shell.conf"

# status KEY: a value that the panel reports about itself.
status() {
    gdbus call --session --dest io.github.davidgelmann.NexusShell.Panel --object-path /io/github/davidgelmann/NexusShell \
        --method io.github.davidgelmann.NexusShell.Component.Status | sed -nE "s/.*'$1': <'?([^>']*)'?>.*/\1/p"
}
status_is() { [[ "$(status "$1")" == "$2" ]]; }
# expect KEY VALUE: fails unless the panel reports VALUE soon.
expect() { wait_for 5 status_is "$1" "$2" || fail "$1 is '$(status "$1")', not '$2'"; }
desktop_manager() {
    gdbus call --session --dest org.kde.KWin --object-path /VirtualDesktopManager \
        --method "$@"
}
kwin_desktop() {
    desktop_manager org.freedesktop.DBus.Properties.Get org.kde.KWin.VirtualDesktopManager current
}
# window_field CLASS NUMBER: a field of the window's line, counted from 1.
window_field() { windows | awk -F'|' -v class="$1" -v field="$2" '$2 == class { print $field; exit }'; }

# The recovery service belongs on the system bus, which the test does not have.
export DBUS_SYSTEM_BUS_ADDRESS="$DBUS_SESSION_BUS_ADDRESS"
start panel
sleep 0.5
picture 1-empty
status_is activeWindow '' || fail "A window name is shown without a window"
[[ "$(status trayItems)" == 0 ]] || fail "The tray is not empty"

# The panel keeps windows out of its area and shows the real window.
foot --maximized sh -c 'sleep 100' 2>/dev/null &
component_pids+=("$!")
expect activeWindow Foot
sleep 0.5
top="$(window_field foot 5)"
[[ "$top" == 50 ]] || fail "A maximised window starts at $top, not below the panel at 50"
picture 2-window

# Its menu opens with the mouse and closes with Escape. The panel must not lose
# the name while the menu has the keyboard.
click 82 27
expect popup window-menu
expect activeWindow Foot
sleep 0.4
picture 3-window-menu
key Escape
expect popup ''
click 82 27
expect popup window-menu
sleep 0.3
# The second entry restores the window.
key Down
key Down
key Return
expect popup ''
sleep 0.5
[[ "$(window_field foot 6)" -lt "$width" ]] || fail "The menu did not restore the window"
click 82 27
sleep 0.3
key Down
key Return
expect activeWindow ''
[[ "$(window_field foot 9)" == true ]] || fail "The menu did not minimise the window"

# Calendar: mouse, a click beside it, keyboard.
click "$((width - 60))" 2
expect popup calendar
sleep 0.4
picture 4-calendar
key Page_Down
key Right
sleep 0.4
picture 5-calendar-keyboard
click 300 600
expect popup ''
component panel Toggle calendar
expect popup calendar
key Escape
expect popup ''

# Without services, quick settings has only what works without them.
component panel Show quick-settings
expect popup quick-settings
sleep 0.4
picture 6-quick-settings-without-services
component panel Hide
expect popup ''

"$fakes" system >"$NEXUS_SESSION_OUTPUT/services.log" 2>&1 &
component_pids+=("$!")
"$fakes" tray Mail mail-unread >"$NEXUS_SESSION_OUTPUT/tray.log" 2>&1 &
mail_pid=$!
component_pids+=("$mail_pid")
expect trayItems 1
"$fakes" tray Network network-wired >"$NEXUS_SESSION_OUTPUT/tray2.log" 2>&1 &
component_pids+=("$!")
expect trayItems 2
sleep 0.6
move "$((width - 200))" 27
sleep 1
picture 7-indicators
key super+a
expect popup quick-settings
sleep 0.5
picture 8-quick-settings
key Escape
expect popup ''

logged() { grep -qxF -- "$1" "$NEXUS_SESSION_OUTPUT/$2.log"; }
# expect_call FILE CALL: fails unless a fake service soon got this call.
expect_call() { wait_for 5 logged "$2" "$1" || fail "$1 did not get '$2': $(tail -n 5 "$NEXUS_SESSION_OUTPUT/$1.log")"; }

# Tray: main action, middle click, menu with submenu.
mail=$((width - 340))
click "$mail" 27
wait_for 5 grep -q '^Item Activate ' "$NEXUS_SESSION_OUTPUT/tray.log" || fail "A click did not activate the tray item"
click "$mail" 27 2
wait_for 5 grep -q '^Item SecondaryActivate ' "$NEXUS_SESSION_OUTPUT/tray.log" || fail "A middle click did nothing"
click "$mail" 27 3
expect popup tray-menu
sleep 0.5
picture 9-tray-menu
key Down
key Down
key Down
key Right
sleep 0.4
picture 10-tray-submenu
key Down
key Return
expect popup ''
wait_for 5 grep -q '^Menu Event 32 clicked' "$NEXUS_SESSION_OUTPUT/tray.log" || fail "The submenu entry was not triggered"

# The closed menu may still cover the panel for a moment.
sleep 0.6
move "$((mail + 1))" 27
x xdotool click 5
wait_for 5 grep -q '^Item Scroll' "$NEXUS_SESSION_OUTPUT/tray.log" || fail "The tray item did not get the wheel"
[[ "$(grep '^Item Scroll' "$NEXUS_SESSION_OUTPUT/tray.log")" == "Item Scroll -120 vertical" ]] || fail "Wrong wheel event"

# The item goes with its application.
kill "$mail_pid"
expect trayItems 1

# Quick settings with the mouse and the keyboard.
desktop_conf="$XDG_CONFIG_HOME/nexus-os/desktop.conf"
status_x=$((width - 220))
click "$status_x" 27
expect popup quick-settings
sleep 0.4
click "$((width - 272))" 98
expect_call services "Network Set WifiEnabled false"
click "$((width - 272))" 162
wait_for 5 grep -qx 'doNotDisturb=true' "$desktop_conf" || fail "Do not disturb was not saved"
click "$((width - 334))" 222
expect_call services "Audio Set Muted true"
sleep 0.4
picture 11-quick-settings-changed
click "$((width - 57))" 421
sleep 0.4
picture 12-confirm
# Escape takes the question back, and only then closes.
key Escape
sleep 0.4
expect popup quick-settings
key Return
sleep 0.3
key Return
sleep 0.4
! grep -q Perform "$NEXUS_SESSION_OUTPUT/services.log" || fail "Cancel did not cancel"
key Return
sleep 0.3
key Tab
key Return
expect_call services "Power Perform power-off"
expect popup ''
sleep 0.3
# The wheel changes the volume.
move "$status_x" 27
x xdotool click 4
expect_call services "Audio Set Volume 0.55"

# Virtual desktops.
status_is currentDesktop 0 || fail "The first virtual desktop is not the current one"
desktop_manager org.kde.KWin.VirtualDesktopManager.createDesktop 1 Work >/dev/null
desktop_manager org.kde.KWin.VirtualDesktopManager.createDesktop 2 Play >/dev/null
first="$(kwin_desktop)"
sleep 0.6
move 400 400
picture 13-desktops
# The dots are where the window name is not, because foot is minimised.
move 82 27
x xdotool click 5
expect currentDesktop 1
click 62 2
expect currentDesktop 0
click 97 2
expect currentDesktop 1
[[ "$(kwin_desktop)" != "$first" ]] || fail "KWin did not switch the virtual desktop"
x xdotool click 5
expect currentDesktop 2
x xdotool click 4
x xdotool click 4
expect currentDesktop 0
[[ "$(kwin_desktop)" == "$first" ]] || fail "KWin did not go back to the first virtual desktop"

# Other shell components: the launcher button and the notification badge.
for name in Launcher Notifications; do
    "$fakes" component "$name" 3 >"$NEXUS_SESSION_OUTPUT/$name.log" 2>&1 &
    component_pids+=("$!")
done
sleep 0.8
picture 14-notifications
click 0 0
expect_call Launcher "Launcher Toggle"
click "$((width - 170))" 27
expect_call Notifications "Notifications Toggle history"

# After a start from a snapshot, the panel and quick settings say so.
"$fakes" snapshot >"$NEXUS_SESSION_OUTPUT/snapshot.log" 2>&1 &
component_pids+=("$!")
expect inSnapshot true
sleep 0.4
component panel Show quick-settings
expect popup quick-settings
sleep 0.5
picture 15-snapshot
