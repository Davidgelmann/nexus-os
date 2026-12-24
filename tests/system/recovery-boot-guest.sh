#!/usr/bin/env bash
# Runs inside the virtual machine of recovery-boot.sh at every start. Lines that
# begin with NEXUS-TEST tell the test program outside what happened.
#
# The stage is in /home, which no restore changes.
set -euo pipefail

say() { echo "NEXUS-TEST $*"; }
fail() {
    say "FAIL $*"
    journalctl --no-pager -b -u nexus-recovery -u nexus-recovery-update -n 40 || true
    exit 1
}
trap 'fail "line $LINENO: $BASH_COMMAND"' ERR

bus=io.github.davidgelmann.NexusRecovery1
path=/io/github/davidgelmann/NexusRecovery1
call() { busctl --timeout=120 call "$bus" "$path" "$bus" "$@"; }
property() { busctl --timeout=120 get-property "$bus" "$path" "$bus" "$1"; }
updates() { property Snapshots | grep -o '"update"' | wc -l; }
# snapshot KIND: the ID of the newest snapshot of a kind. busctl has JSON, and
# every dictionary is on its own line then.
snapshot() {
    busctl --json=pretty get-property "$bus" "$path" "$bus" Snapshots | tr -d ' \t\n' |
        sed 's/},{"created"/\n&/g; s/},{"/\n&/g' | grep -F "\"$1\"" | grep -oE '[0-9]{8}-[0-9]{6}(-[0-9]+)?' | head -n 1
}
expect() { [[ "$2" == "$3" ]] || fail "$1: expected '$3', found '$2'"; }
next() {
    echo "$1" >/home/stage
    sync
}
restart() {
    say "RESTART"
    systemctl reboot
}

version="$(</etc/nexus-version)"
stage="$(cat /home/stage 2>/dev/null || echo 1)"
if grep -q nexus.snapshot= /proc/cmdline; then
    stage=menu
fi
say "stage $stage, version $version, root $(findmnt -no FSTYPE,FSROOT / | tr -s ' ')"
[[ "$(</home/letter)" == letter ]] || fail "a personal file changed"

case "$stage" in
1)
    expect Supported "$(property Supported)" 'b true'
    if runuser -u nobody -- busctl call "$bus" "$path" "$bus" CreateSnapshot s x >/tmp/out 2>&1; then
        fail "a user without rights made a snapshot"
    fi
    say "refused for nobody: $(</tmp/out)"
    systemd-analyze security --no-pager nexus-recovery.service | tail -n 1
    start="$(date +%s%N)"
    apt-get install -y /home/bad-update.deb
    say "the update took $((($(date +%s%N) - start) / 1000000)) ms"
    expect "update snapshots" "$(updates)" 1
    expect version "$(</etc/nexus-version)" bad
    ! findmnt /run/nexus-recovery/top || fail "the top level is visible"
    next 2
    restart
    ;;
2)
    fail "the broken system started"
    ;;
menu)
    expect version "$version" good
    expect "root file system" "$(findmnt -no FSTYPE /)" overlay
    touch /etc/only-in-memory
    expect Supported "$(property Supported)" 'b true'
    id="$(grep -o 'nexus.snapshot=[^ ]*' /proc/cmdline)"
    id="${id#*=}"
    say "failed units: $(systemctl --failed --plain --no-legend --no-pager | tr '\n' ';')"
    next 3
    call RestoreSnapshot s "$id"
    # No sync here: the restore has to be on the disk by itself.
    say "CUT-POWER"
    ;;
3)
    # The broken system from stage 1 is kept, and nothing of the menu stage is.
    expect version "$version" good
    [[ ! -e /etc/only-in-memory ]] || fail "a change in the started snapshot stayed"
    expect "root folder" "$(findmnt -no FSROOT /)" /@
    expect PendingRestore "$(property PendingRestore)" 's ""'
    replaced="$(snapshot before-restore)"
    [[ -n "$replaced" ]] || fail "the replaced system was not kept: $(property Snapshots)"

    call RestoreSnapshot s "$replaced"
    if apt-get install -y --reinstall /home/bad-update.deb; then
        fail "an update was possible while a restore waits"
    fi
    before="$(sha256sum /boot/grub/grub.cfg)"
    if update-grub; then
        fail "update-grub worked while a restore waits"
    fi
    expect "GRUB menu" "$(sha256sum /boot/grub/grub.cfg)" "$before"
    call CancelRestore
    expect PendingRestore "$(property PendingRestore)" 's ""'
    update-grub
    next 4
    restart
    ;;
4)
    expect version "$version" good
    expect "update snapshots" "$(updates)" 1
    apt-get install -y /home/good-update.deb
    expect "update snapshots after APT" "$(updates)" 2
    pkgcli --no-color --yes remove nexus-good-update
    if dpkg-query --status nexus-good-update >/dev/null 2>&1; then
        fail "PackageKit did not remove the package"
    fi
    expect "update snapshots after PackageKit" "$(updates)" 3
    start="$(date +%s%N)"
    /usr/libexec/nexus-recovery/apt-hook
    say "the hook alone took $((($(date +%s%N) - start) / 1000000)) ms"
    id="$(call CreateSnapshot s manual | cut -d '"' -f 2)"
    echo changed >/etc/nexus-version
    call RestoreSnapshot s "$id"
    next 5
    restart
    ;;
5)
    expect version "$version" good
    expect "root folder" "$(findmnt -no FSROOT /)" /@
    property Snapshots
    say "DONE"
    systemctl poweroff
    ;;
*) fail "unknown stage $stage" ;;
esac
