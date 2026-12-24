#!/usr/bin/env bash
# Collects evidence inside a booted image for tests/iso/boot-image.sh. It is
# not part of any image: the test passes it in as a systemd credential through
# the virtual machine's firmware tables, and systemd runs it as root.
#
# Usage: boot-image.guest.sh PORT DEADLINE SETTLE
#
#   PORT      serial device that carries the report to the host
#   DEADLINE  Unix time after which to report whatever there is
#   SETTLE    seconds to keep watching the desktop once it is up
#
# It waits until systemd has finished starting and KWin and all parts of the
# NEXUS shell are running, then sends the report. It only reads state and judges
# nothing. The host does.
#
# Report format: "@nexus status TEXT" lines while waiting, then a base64 block
# between "@nexus begin" and "@nexus end SHA256". Decoded, it has one part for
# each section: "@@ NAME", "|" lines from stdout, "!" lines from stderr and
# "@@end EXIT_CODE".
set -uo pipefail
export LC_ALL=C.UTF-8 SYSTEMD_COLORS=0 SYSTEMD_PAGER=cat PAGER=cat

port="$1"
deadline="$2"
settle="$3"

stty -F "$port" raw -echo
exec 3>"$port"
say() { printf '\n@nexus %s\n' "$*" >&3; }
say "status collector started"

work="$(mktemp -d /run/nexus-boot-test.XXXXXX)" || exit 1
trap 'rm -rf -- "${work:?}"' EXIT
report="$work/report"
samples="$work/samples"
: >"$samples"

# section NAME COMMAND...: adds the output of a command or function.
section() {
    local name="$1" status=0 stream mark
    shift
    "$@" >"$work/out" 2>"$work/err" </dev/null || status=$?
    {
        printf '@@ %s\n' "$name"
        for stream in out err; do
            [[ "$stream" == out ]] && mark='|' || mark='!'
            sed "s/^/$mark/" "$work/$stream"
            # Ends a last line that has no line break.
            [[ -z "$(tail -c 1 "$work/$stream")" ]] || echo
        done
        printf '@@end %s\n' "$status"
    } >>"$report"
}

# limited COMMAND...: one stuck command must not keep the report back.
limited() { timeout --kill-after=5 60 "$@"; }

readonly DESKTOP=(kwin_wayland nexus-background nexus-panel nexus-dock nexus-launcher nexus-notifications)

# Prints "NAME PID PPID UID" for the processes that make up the desktop.
desktop_processes() {
    local directory name
    for directory in /proc/[0-9]*; do
        { read -r name <"$directory/comm"; } 2>/dev/null || continue
        # The kernel keeps 15 characters of a name.
        case "$name" in
        nexus-backgroun) name=nexus-background ;;
        nexus-notificat) name=nexus-notifications ;;
        esac
        case " ${DESKTOP[*]} plasmashell " in
        *" $name "*)
            awk -v name="$name" -v pid="${directory#/proc/}" \
                '$1 == "PPid:" { parent = $2 } $1 == "Uid:" { uid = $2 }
                 END { if (uid != "") print name, pid, parent, uid }' "$directory/status" 2>/dev/null
            ;;
        esac
    done
    return 0
}

sessions() {
    local id
    limited loginctl list-sessions --no-legend | while read -r id _; do
        limited loginctl show-session "$id" -p Id -p Name -p User -p Type -p Class \
            -p State -p Active -p Seat -p Desktop -p Service -p Remote </dev/null
        echo
    done
}

# Prints the user ID of the first session that belongs to a person.
session_user() {
    sessions | awk -F = '$1 == "User" { user = $2 } $1 == "Class" { class = $2 }
        $0 == "" { if (class ~ /^user/ && !found) { print user; found = 1 } }'
}

# as_user COMMAND...: with the session user's rights and message bus.
as_user() {
    [[ -n "$user" ]] || { echo "no user session" >&2 && return 1; }
    limited setpriv --reuid "$user" --regid "$(id -g "$user")" --init-groups \
        env HOME=/ "XDG_RUNTIME_DIR=/run/user/$user" \
        "DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/$user/bus" "$@"
}

# Prints the state of the services behind the desktop. Those of the NEXUS shell
# only count as active once they have their name on the session bus.
desktop_services() {
    as_user systemctl --user show plasma-kwin_wayland.service "${DESKTOP[@]:1}" \
        -p Id -p ActiveState -p NRestarts
}

failed_unit_details() {
    local unit
    limited systemctl list-units --failed --all --plain --no-legend | while read -r unit _; do
        echo "== $unit"
        limited systemctl show "$unit" -p Description -p Result -p ExecMainStatus -p ExecMainCode </dev/null
        limited journalctl -q -b -u "$unit" -n 30 --no-pager -o short-monotonic </dev/null
    done
}

graphics() {
    local card driver mode name
    for card in /sys/class/drm/card*; do
        if [[ -r "$card/status" ]]; then
            mode="$(head -n 1 "$card/modes")"
            echo "connector ${card##*/} status=$(<"$card/status") mode=${mode:-none}"
        elif [[ -e "$card/device/driver" ]]; then
            driver="$(readlink -f "$card/device/driver")"
            # The bus driver of a virtual card is not its graphics driver.
            name="$(cut -d ' ' -f 1 "/sys/kernel/debug/dri/${card##*card}/name" 2>/dev/null)"
            echo "device ${card##*/} driver=${driver##*/} drm=${name:-unknown}"
        fi
    done
}

crash_records() {
    local file
    for file in /var/crash/* /var/lib/systemd/coredump/* /var/lib/apport/coredump/*; do
        [[ ! -f "$file" ]] || echo "file $file"
    done
    if command -v coredumpctl >/dev/null; then
        limited coredumpctl list --no-legend --no-pager 2>/dev/null | sed 's/^/coredumpctl /'
    fi
    limited journalctl -q -b -o cat --no-pager |
        grep -aE 'segfault at|general protection fault|trap (invalid opcode|int3)|dumped core|code=dumped' |
        head -n 50 | sed 's/^/journal /'
    return 0
}

firmware() {
    local variable
    if [[ -d /sys/firmware/efi ]]; then
        echo uefi
        for variable in /sys/firmware/efi/efivars/SecureBoot-*; do
            # Four bytes of attributes come before the value.
            [[ ! -r "$variable" ]] || echo "secure_boot=$(od -An -tu1 -j4 -N1 "$variable" | tr -d ' ')"
        done
    else
        echo bios
    fi
}

ready_since=
last_status=
while :; do
    now="$(cut -d ' ' -f 1 /proc/uptime)"
    state="$(limited systemctl is-system-running 2>/dev/null)"
    processes="$(desktop_processes)"
    user="$(session_user 2>/dev/null)"
    echo "sample $now ${state:-unknown}" >>"$samples"
    [[ -z "$processes" ]] || printf '%s\n' "$processes" >>"$samples"

    missing=()
    for name in "${DESKTOP[@]}"; do
        [[ -n "$user" ]] && grep -q "^$name .* $user\$" <<<"$processes" || missing+=("$name")
    done
    if [[ ${#missing[@]} -eq 0 ]]; then
        active="$(desktop_services 2>/dev/null | grep -c '^ActiveState=active$')"
        [[ "$active" == "${#DESKTOP[@]}" ]] || missing=(active-services)
    fi
    status="system=${state:-unknown} session_user=${user:-none} missing=${missing[*]:-nothing}"
    if [[ "$status" != "$last_status" ]]; then
        say "status uptime=$now $status"
        last_status="$status"
    fi

    # Other states mean that systemd is still starting units.
    if [[ ${#missing[@]} -eq 0 && "$state" =~ ^(running|degraded)$ ]]; then
        [[ -n "$ready_since" ]] || ready_since="$SECONDS"
        if ((SECONDS - ready_since >= settle)); then
            reason="desktop up for $settle seconds"
            break
        fi
    else
        ready_since=
    fi
    if ((EPOCHSECONDS >= deadline)); then
        reason="deadline reached"
        break
    fi
    sleep 3
done

say "status collecting evidence: $reason"
section collector echo "$reason"
section samples cat "$samples"
section system-state limited systemctl is-system-running
section jobs limited systemctl list-jobs --no-legend --no-pager
section failed-units limited systemctl list-units --failed --all --plain --no-legend
section failed-unit-details failed_unit_details
section sessions sessions
section display-manager limited systemctl show display-manager.service -p Id -p ActiveState -p SubState -p NRestarts
section user-state as_user systemctl --user is-system-running
section user-failed-units as_user systemctl --user list-units --failed --all --plain --no-legend
section user-restarts desktop_services
section kwin-support as_user busctl --user --json=short call org.kde.KWin /KWin org.kde.KWin supportInformation
section crashes crash_records
section os-release cat /etc/os-release
section hostname cat /proc/sys/kernel/hostname
section kernel uname -r
section cmdline cat /proc/cmdline
section firmware firmware
section systemd-version limited systemctl --version
section virtualization limited systemd-detect-virt
section boot-time limited systemd-analyze time
section memory cat /proc/meminfo
section graphics graphics
section addresses limited ip -json address
section routes limited ip -json route
section resolver cat /etc/resolv.conf
section sound-cards cat /proc/asound/cards
section sound-server as_user wpctl status
section input cat /proc/bus/input/devices
section storage limited lsblk --json --bytes --output NAME,TYPE,SIZE,FSTYPE,LABEL,MOUNTPOINTS
section mounts limited findmnt --json --output TARGET,SOURCE,FSTYPE
section pci limited lspci -k
section modules cat /proc/modules
section architectures limited dpkg --print-foreign-architectures
section ntsync limited stat -c '%F %a' /dev/ntsync
section kernel-errors limited journalctl -q -b -k -p err -o short-monotonic --no-pager
section journal-errors limited journalctl -q -b -p err -n 200 -o short-monotonic --no-pager
section processes limited ps -eo pid,ppid,user,stat,rss,etimes,comm

checksum="$(sha256sum "$report")"
say begin
base64 "$report" >&3
say "end ${checksum%% *}"
