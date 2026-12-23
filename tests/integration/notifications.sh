#!/usr/bin/env bash
# Tests nexus-notifications with real clients. Run it with session.sh. The
# argument "dark" makes the pictures in dark mode. Positions are for the
# default screen size: toasts are at the top right, 380 pixels wide, the first
# one starts 60 pixels below the top of the screen.
set -euo pipefail

name=org.freedesktop.Notifications
bus="$NEXUS_SESSION_OUTPUT/bus.log"
client="${NEXUS_BUILD_DIR:-$NEXUS_REPO/build/dev}/tests/unit/notifications/busclient"
pids=()
# shellcheck disable=SC2154 # The library sets it.
trap 'code=$?; kill "${pids[@]}" 2>/dev/null; echo "$code" >"$NEXUS_STATUS_FILE"; stop_components' EXIT

[[ -x "$client" ]] || fail "missing $client, build everything first"
mkdir -p "$XDG_CONFIG_HOME/nexus-os"
if [[ "${1:-}" == dark ]]; then
    printf '[appearance]\ncolorMode=Dark\n' >"$XDG_CONFIG_HOME/nexus-os/nexus-shell.conf"
fi

notify() {
    gdbus call --session --dest "$name" --object-path /org/freedesktop/Notifications --method "$name.$1" "${@:2}"
}
osd() {
    gdbus call --session --dest org.kde.plasmashell --object-path /org/kde/osdService \
        --method "org.kde.osdService.$1" "${@:2}" >/dev/null
}
do_not_disturb() { printf '[notifications]\ndoNotDisturb=%s\n' "$1" >"$XDG_CONFIG_HOME/nexus-os/desktop.conf"; }
status() {
    gdbus call --session --dest io.github.davidgelmann.NexusShell.Notifications \
        --object-path /io/github/davidgelmann/NexusShell \
        --method io.github.davidgelmann.NexusShell.Component.Status
}
status_has() { status | grep -qF -- "$1"; }
# Layer surfaces have no title, so their geometry tells them apart.
declare -A geometry=([toasts]="868|48|412|752" [history]="0|48|1280|752" [osd]="430|680|420|96")
window() { windows | grep -F "nexus-notifications||${geometry[$1]}|"; }
no_window() { ! window "$1"; }
active() { windows | awk -F'|' '$8 == "true" { print $2 }'; }
# signals: "MEMBER ID VALUE" for each signal of the notification service.
signals() {
    awk '/^signal/ { match($0, /member=[A-Za-z]+/); member = substr($0, RSTART + 7, RLENGTH - 7); id = "" }
        /^(method|error)/ { member = "" }
        member != "" && /^ +(uint32|string)/ {
            value = $2; gsub(/"/, "", value)
            if (id == "") id = value; else { print member, id, value; member = "" }
        }' "$bus"
}
signalled() { signals | grep -qx -- "$1"; }
clear_all() {
    component notifications Show history
    wait_for 5 window history
    sleep 0.4
    click 1210 87
    wait_for 5 status_has "'unread': <0>"
    sleep 0.4
    key Escape
    wait_for 5 no_window history
}

dbus-monitor --session "interface='$name'" >"$bus" &
pids+=("$!")

# --- Another notification service has the name
"$client" own "$name" &
other=$!
wait_for 5 gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
    --method org.freedesktop.DBus.GetNameOwner "$name"
start notifications
status_has "'serverActive': <false>" || fail "claims to be the service although another process is"
grep -q "belongs to busclient" "$NEXUS_SESSION_OUTPUT/notifications.log" || fail "does not log the other service"
kill "$other"
wait_for 5 status_has "'serverActive': <true>"
start panel

# --- A window below, which records mouse clicks
# shellcheck disable=SC2016 # The inner shell expands it.
foot --window-size-pixels=1000x700 bash -c 'printf "\033[?1000h\033[?1006h"; stty raw -echo; cat >"$1"' _ \
    "$NEXUS_SESSION_OUTPUT/mouse" 2>/dev/null &
pids+=("$!")
wait_for 10 test -e "$NEXUS_SESSION_OUTPUT/mouse"
wait_for 5 bash -c "source '$NEXUS_SESSION_LIB'; windows | grep -q '|foot|.*|true|false$'"
clicks() { grep -o $'\033\\[<0;[0-9;]*M' "$NEXUS_SESSION_OUTPUT/mouse" | wc -l; }

# --- A toast appears, does not take the focus, and lets clicks beside it pass
notify-send -a Calendar -i view-calendar -t 0 -A yes=Accept -A no=Decline "Design review" "Starts in 10 minutes in room 4" \
    >"$NEXUS_SESSION_OUTPUT/action" &
wait_for 5 window toasts
sleep 0.8
picture toast
status_has "'unread': <1>" || fail "a new notification is not unread: $(status)"
[[ "$(active)" == foot ]] || fail "a toast took the focus: $(active)"
click 1000 500
sleep 0.3
[[ "$(clicks)" == 1 ]] || fail "a click below the toast did not reach the window"
click 1000 80
sleep 0.3
[[ "$(clicks)" == 1 ]] || fail "a click on the toast went to the window below"

# --- The action reaches the sender
click 937 170
wait_for 5 grep -qx yes "$NEXUS_SESSION_OUTPUT/action"
signals | grep -q "^ActionInvoked [0-9]* yes$" || fail "no ActionInvoked signal"
wait_for 5 no_window toasts
status_has "'unread': <0>" || fail "still unread after its action"

# --- Timeout and close reasons: 1 expired, 2 closed by the user, 3 by the application
move 300 600
id="$(notify-send -p -a Timer -t 1500 "Gone soon")"
sleep 0.8
signalled "NotificationClosed $id 1" && fail "expired too early"
wait_for 2 signalled "NotificationClosed $id 1"

id="$(notify-send -p -a Timer -t 1500 "Under the pointer")"
sleep 0.6
move 1000 80
sleep 2.5
signalled "NotificationClosed $id 1" && fail "the time went on under the pointer"
move 300 600
wait_for 3 signalled "NotificationClosed $id 1"

id="$(notify-send -p -a Timer -t 0 "Close me")"
sleep 0.8
click 1237 84
wait_for 3 signalled "NotificationClosed $id 2"

id="$(notify-send -p -a Timer -t 0 "Swipe me")"
sleep 0.8
x xdotool mousemove 1000 80 mousedown 1 mousemove 1030 82 mousemove 1060 82 sleep 0.05 mousemove 1090 82 sleep 0.2 mouseup 1
sleep 0.8
signalled "NotificationClosed $id 2" && fail "a short drag closed the toast"
x xdotool mousemove 950 80 mousedown 1 mousemove 980 82 mousemove 1050 82 sleep 0.05 mousemove 1150 82 sleep 0.05
picture swipe
x xdotool mousemove 1200 82 mouseup 1
wait_for 3 signalled "NotificationClosed $id 2"

id="$(notify-send -p -a Timer -t 0 "The application closes me")"
notify CloseNotification "$id" >/dev/null
wait_for 3 signalled "NotificationClosed $id 3"
move 300 600

# --- Replacing by ID updates the same toast
id="$(notify-send -p -a Player -t 0 "First song" "By nobody")"
sleep 0.6
picture replace-before
[[ "$(notify-send -p -r "$id" -a Player -t 0 "Second song" "A longer line that says who plays it and where it is from")" == "$id" ]] ||
    fail "the replacement has another ID"
sleep 0.6
picture replace-after
cmp -s "$NEXUS_SESSION_OUTPUT/replace-before.png" "$NEXUS_SESSION_OUTPUT/replace-after.png" && fail "the toast did not change"
status | grep -q "'unread': <[23]>" || fail "unexpected number after replacing: $(status)"
clear_all

# --- Hostile markup loads and runs nothing
python3 -m http.server --bind 127.0.0.1 --directory "$XDG_RUNTIME_DIR" 8199 >"$NEXUS_SESSION_OUTPUT/http.log" 2>&1 &
pids+=("$!")
wait_for 5 bash -c 'exec 3<>/dev/tcp/127.0.0.1/8199 && printf "GET / HTTP/1.0\r\n\r\n" >&3 && grep -q 200 <&3'
wait_for 5 grep -q GET "$NEXUS_SESSION_OUTPUT/http.log"
requests="$(wc -l <"$NEXUS_SESSION_OUTPUT/http.log")"
url=http://127.0.0.1:8199
notify-send -a "<b>Evil</b><img src='$url/app.png'>" -i "$url/icon.png" -t 0 "<img src='$url/summary.png'><b>Title</b>" \
    "<img src=\"$url/body.png\" alt=\"a picture\"/><script>run()</script><style>@import url($url/a.css)</style> <a href=\"javascript:run()\">script</a> <a href=\"$url/page\">page</a> <b>bold</b> 1 &lt; 2"
notify-send -a Evil -t 0 "Broken" "<b><i><a href=\"$url/x\"><img src=\"$url/y.png\" 1 < 2 && unclosed"
notify Notify Evil 0 "$url/icon.png" "Picture from the net" "" "[]" "{'image-path': <'$url/image.png'>, 'sound-file': <'$url/s.ogg'>}" 0 >/dev/null
notify Notify Evil 0 "/dev/zero" "Endless icon" "" "[]" "{'image-path': <'/dev/zero'>}" 0 >/dev/null
sleep 1
picture hostile
status_has "'unread': <4>" || fail "hostile notifications broke the service: $(status)"
[[ "$(wc -l <"$NEXUS_SESSION_OUTPUT/http.log")" == "$requests" ]] || fail "something was loaded: $(tail -1 "$NEXUS_SESSION_OUTPUT/http.log")"
clear_all

# --- An inline reply gets the keyboard, and only then
notify-send -p -a Chat -i dialog-messages -t 0 -A "inline-reply=Reply" \
    -h "string:x-kde-reply-placeholder-text:Reply to Anna" "Anna" "Are you coming?" >"$NEXUS_SESSION_OUTPUT/chat" &
wait_for 5 grep -q . "$NEXUS_SESSION_OUTPUT/chat"
id="$(head -1 "$NEXUS_SESSION_OUTPUT/chat")"
sleep 0.8
[[ "$(active)" == foot ]] || fail "a toast with a reply took the focus"
click 930 170
sleep 0.5
[[ "$(active)" == nexus-notifications ]] || fail "the reply has no keyboard: $(active)"
type_text "Yes"
sleep 0.2
picture reply
key Return
wait_for 3 signalled "NotificationReplied $id Yes"
wait_for 3 no_window toasts
[[ "$(active)" == foot ]] || fail "the focus did not go back: $(active)"

# --- A job with pause and cancel
"$client" job >"$NEXUS_SESSION_OUTPUT/job" &
pids+=("$!")
wait_for 5 window toasts
sleep 0.8
picture job
click 1235 145
wait_for 3 grep -qx suspend "$NEXUS_SESSION_OUTPUT/job"
sleep 0.4
click 1235 145
wait_for 3 grep -qx resume "$NEXUS_SESSION_OUTPUT/job"
click 937 186
wait_for 3 grep -qx cancel "$NEXUS_SESSION_OUTPUT/job"
clear_all

# --- Many at once: four toasts and a chip
for i in 1 2 3 4 5 6; do
    notify-send -a "Chat" -i dialog-messages "Message $i" "Hello from number $i"
done
notify-send -a Mail -i mail-unread "Anna Berger" \
    "Are we still on for <b>lunch</b> tomorrow? I found a <a href=\"https://example.org\">place near the river</a> that opens at noon &amp; has a terrace."
sleep 0.8
picture many
status_has "'unread': <7>" || fail "wrong number of unread: $(status)"

# --- The history: shortcut, unread, keyboard
key super+n
wait_for 5 window history
wait_for 5 status_has "'unread': <0>"
no_window toasts || fail "toasts beside the open history"
sleep 0.6
picture history
notify-send -a Mail -i mail-unread "While the history is open"
sleep 0.8
status_has "'unread': <0>" || fail "a notification in the open history is unread"
no_window toasts || fail "a toast beside the open history"
picture history-new
before="$(signals | grep -c '^NotificationClosed [0-9]* 2$')"
key Down
sleep 0.2
key Delete
sleep 0.6
[[ "$(signals | grep -c '^NotificationClosed [0-9]* 2$')" == $((before + 1)) ]] || fail "Delete did not remove one notification"
key super+n
wait_for 5 no_window history
clear_all

# --- Do not disturb holds back all but critical ones
do_not_disturb true
wait_for 5 status_has "'doNotDisturb': <true>"
gdbus call --session --dest "$name" --object-path /org/freedesktop/Notifications \
    --method org.freedesktop.DBus.Properties.Get "$name" Inhibited | grep -q true || fail "applications do not see the inhibition"
notify-send -a Mail "Quiet"
sleep 0.5
no_window toasts || fail "a normal notification appeared"
status_has "'unread': <1>" || fail "a notification got lost: $(status)"
notify-send -a Power -i battery-low -u critical "Battery is at 5 percent" "Connect the charger now."
wait_for 5 window toasts
sleep 0.6
picture do-not-disturb
component notifications Show history
sleep 0.9
picture history-quiet
key Escape
do_not_disturb false
wait_for 5 status_has "'doNotDisturb': <false>"
sleep 0.5
no_window toasts || fail "old notifications appeared after do not disturb"
clear_all
component notifications Show history
sleep 0.9
picture history-empty
component notifications Hide
wait_for 5 no_window history

# --- The on-screen display
osd volumeChanged 40
wait_for 2 window osd
sleep 0.4
picture osd-volume
[[ "$(active)" == foot ]] || fail "the on-screen display took the focus: $(active)"
before="$(clicks)"
click 640 720
sleep 0.3
[[ "$(clicks)" == $((before + 1)) ]] || fail "a click on the on-screen display did not reach the window"
wait_for 3 no_window osd
osd microphoneVolumeChanged 0
sleep 0.4
picture osd-microphone
osd screenBrightnessChanged 70 one Screen 0 "(0,0,1280,800)"
sleep 0.4
picture osd-brightness
osd kbdLayoutChanged Deutsch
sleep 0.4
picture osd-keyboard
wait_for 3 no_window osd

if grep -E 'qrc:|qml:|TypeError|Binding loop' "$NEXUS_SESSION_OUTPUT/notifications.log"; then
    fail "QML warnings in notifications.log"
fi
echo "all checks passed"
