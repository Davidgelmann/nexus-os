#!/usr/bin/env bash
# The background in a real session: position, wallpaper, picture and menu.
# shellcheck source=tests/integration/session-lib.sh
source "$NEXUS_REPO/tests/integration/session-lib.sh"

size="${NEXUS_SESSION_SIZE:-1280x800}"
width="${size%x*}" height="${size#*x}"
settings="$XDG_CONFIG_HOME/nexus-os/desktop.conf"

# color X Y: the colour of one pixel of the screen, as RRGGBB.
color() {
    x import -window root -crop "1x1+$1+$2" -depth 8 txt:- | grep -oE '#[0-9A-F]{6}' | head -n 1 | tr -d '#'
}
has_color() { [[ "$(color "$2" "$3")" == "$1" ]]; }
# The menu is the second window of this program, on the overlay layer.
is_open() { windows | grep -q '^9|nexus-background|'; }
terminal_is_active() { windows | grep -q '|terminal|.*|true|false$'; }
is_closed() { ! is_open; }

mode() {
    mkdir -p "$XDG_CONFIG_HOME/nexus-os"
    printf '[appearance]\ncolorMode=%s\n' "$1" >"$XDG_CONFIG_HOME/nexus-os/nexus-shell.conf"
}

# The menu lists only applications that KDE finds, which needs a menu file.
mkdir -p "$XDG_CONFIG_HOME/menus" "$XDG_DATA_HOME/applications"
cat >"$XDG_CONFIG_HOME/menus/applications.menu" <<'MENU'
<!DOCTYPE Menu PUBLIC "-//freedesktop//DTD Menu 1.0//EN" "http://www.freedesktop.org/standards/menu-spec/1.0/menu.dtd">
<Menu><Name>Applications</Name><DefaultAppDirs/><Include><All/></Include></Menu>
MENU
printf '[Desktop Entry]\nType=Application\nName=Display\nNoDisplay=true\nExec=touch %s\n' \
    "$XDG_RUNTIME_DIR/display-started" >"$XDG_DATA_HOME/applications/kcm_kscreen.desktop"

mode Light
start background

# It covers the whole screen on the lowest layer, below everything, and never has the focus.
expected="0|nexus-background||0|0|$width|$height|false|false"
is_shown() { found="$(windows)" && [[ -n "$found" ]]; }
wait_for 10 is_shown || fail "no window"
[[ "$found" == "$expected" ]] || fail "the background is not below everything on the full screen: $found"
picture wallpaper-light
light="$(color 20 20)"
[[ "$light" != 000000 ]] || fail "the screen is black"

mode Dark
wait_for 5 bash -c "! DISPLAY=$NEXUS_X_DISPLAY import -window root -crop 1x1+20+20 -depth 8 txt:- | grep -q '#$light'" ||
    fail "the wallpaper does not follow the colour mode"
sleep 0.5
picture wallpaper-dark
dark="$(color 20 20)"

# A window keeps the focus when the desktop is clicked with the left button.
foot --title=terminal >"$NEXUS_SESSION_OUTPUT/foot.log" 2>&1 &
component_pids+=("$!")
wait_for 10 terminal_is_active || fail "the terminal did not open"
click 10 $((height - 10))
sleep 0.5
terminal_is_active || fail "a click on the desktop took the focus"
kill "${component_pids[-1]}"

# The menu opens at the pointer and closes with Escape and a click beside it.
click 300 200 3
wait_for 5 is_open || fail "no menu after a right click"
sleep 0.5
picture menu-dark
key Escape
wait_for 5 is_closed || fail "Escape did not close the menu"
click $((width - 5)) $((height - 5)) 3
wait_for 5 is_open || fail "no menu in the corner"
sleep 0.5
picture menu-corner
click 20 20
wait_for 5 is_closed || fail "a click beside the menu did not close it"

# Keyboard: the second line starts the display settings.
component background Show menu
wait_for 5 is_open || fail "no menu over D-Bus"
sleep 0.5
key Down
key Down
sleep 0.3
picture menu-keyboard
key Return
settings_window() { windows | grep '|[^|]*nexus-\?settings|' -i; }
wait_for 20 settings_window || fail "the NEXUS settings did not open"
settings_pid="$(pgrep -f 'nexus-settings --page display')" || fail "the settings are not at the display page"
[[ ! -e "$XDG_RUNTIME_DIR/display-started" ]] || fail "Plasma's display settings started too"
wait_for 5 is_closed || fail "the menu stayed open"
sleep 1
picture settings
kill "$settings_pid"

# Without the NEXUS settings, the menu offers Plasma's.
rm "${XDG_DATA_DIRS%%:*}/applications/io.github.davidgelmann.NexusSettings.desktop"
stop_components
component_pids=()
sleep 0.5
start background
component background Show menu
wait_for 5 is_open || fail "no menu after a restart"
sleep 0.5
picture menu-plasma
key Down
key Down
key Return
wait_for 10 test -e "$XDG_RUNTIME_DIR/display-started" || fail "Plasma's display settings did not start"
wait_for 5 is_closed || fail "the menu stayed open after Plasma's settings"

# A picture replaces the wallpaper and fills the screen.
convert -size 3000x3000 xc:'#336699' "$HOME/my picture #1.png"
printf '[background]\npicture=%s\n' "$HOME/my picture #1.png" >"$settings"
wait_for 10 has_color 336699 20 20 || fail "the picture is not shown"
wait_for 10 has_color 336699 $((width - 5)) $((height - 5)) || fail "the picture does not fill the screen"

mode Light
click 300 200 3
wait_for 5 is_open || fail "no menu over the picture"
sleep 0.5
picture menu-picture-light
# Without a portal the problem is shown instead of nothing.
key Down
key Return
sleep 1
is_open || fail "the missing file dialog was not reported"
sleep 0.5
move 340 320
sleep 0.3
picture menu-problem
# The second line goes back to the NEXUS wallpaper.
key Down
key Down
key Return
wait_for 10 has_color "$light" 20 20 || fail "the wallpaper did not come back"
if grep -q '^picture=.' "$settings"; then fail "the picture is still stored"; fi

# A broken file gives the NEXUS wallpaper.
echo "not a picture" >"$HOME/broken.png"
printf '[background]\npicture=%s\n' "$HOME/my picture #1.png" >"$settings"
wait_for 10 has_color 336699 20 20 || fail "the picture is not shown again"
printf '[background]\npicture=%s\n' "$HOME/broken.png" >"$settings"
wait_for 10 has_color "$light" 20 20 || fail "a broken picture does not fall back"
echo "light $light, dark $dark"

# Two screens: one background on each. A second KWin without a display is
# enough, because only the positions count.
stop_components
mkdir -p "$NEXUS_SESSION_OUTPUT/screens"
cat >"$XDG_RUNTIME_DIR/screens.sh" <<'SCREENS'
#!/usr/bin/env bash
source "$NEXUS_SESSION_LIB"
trap stop_components EXIT
start background
sleep 2
windows >"$NEXUS_SESSION_OUTPUT/windows"
SCREENS
chmod +x "$XDG_RUNTIME_DIR/screens.sh"
NEXUS_SESSION_OUTPUT="$NEXUS_SESSION_OUTPUT/screens" bash -c 'timeout 30 dbus-run-session -- kwin_wayland --virtual \
    --output-count 2 --width 640 --height 480 --no-lockscreen --socket nexus-screens \
    --exit-with-session "$XDG_RUNTIME_DIR/screens.sh" >"$NEXUS_SESSION_OUTPUT/kwin.log" 2>&1' || true
found="$(sort "$NEXUS_SESSION_OUTPUT/screens/windows")"
[[ "$found" == $'0|nexus-background||0|0|640|480|false|false\n0|nexus-background||640|0|640|480|false|false' ]] ||
    fail "not one background on each of two screens: $found"
