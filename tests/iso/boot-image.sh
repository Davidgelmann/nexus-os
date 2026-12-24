#!/usr/bin/env bash
# Boots a NEXUS OS image in QEMU the way a computer does, from firmware through
# the image's own boot loader, and checks that the NEXUS desktop runs on Wayland.
#
# Usage: tests/iso/boot-image.sh --iso FILE --firmware bios|uefi [OPTION]...
#
#   --iso FILE         image to boot, opened read-only
#   --firmware NAME    bios (SeaBIOS) or uefi (OVMF)
#   --secure-boot      with uefi: enforce Secure Boot with Microsoft's keys
#   --usb              attach the image as a USB stick instead of a CD
#   --output DIR       results, default build/boot-test/FIRMWARE, with
#                      -secure-boot and -usb added when used
#   --timeout SECONDS  limit for the whole test, default 900 with KVM and 5400
#                      with software emulation (TCG)
#   --dry-run          print the QEMU command without running it
#   -h, --help         show this help
#
# The image contains no test code and its boot entry is used unchanged. The
# collector boot-image.guest.sh and two units enter the guest as systemd
# credentials in the SMBIOS tables. The guest has a network with DHCP but no
# way out of it. Earlier results in DIR are replaced:
#
#   summary.txt, result.json   verdict and findings
#   desktop.png, screens/      final screen, and the screen during the boot
#   serial.log                 journal of the guest, live on its first port
#   guest.log, evidence.txt    second port as received, and its decoded report
#   qemu.log, qemu-command.txt
#
# Exit codes: 0 passed, 1 a check failed, 2 usage, 3 missing command or
# firmware, 5 not enough disk space, 7 no report from the guest in time,
# 8 QEMU failed.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/../../tools/lib/common.sh"

here="$REPO_ROOT/tests/iso"
firmware_dir="${NEXUS_OVMF_DIR:-/usr/share/OVMF}"
iso='' firmware='' output='' timeout='' secure_boot=0 usb=0
while [[ $# -gt 0 ]]; do
    case "$1" in
    --iso)
        iso="$(option_value "$@")"
        shift 2
        ;;
    --firmware)
        firmware="$(option_value "$@")"
        shift 2
        ;;
    --output)
        output="$(option_value "$@")"
        shift 2
        ;;
    --timeout)
        timeout="$(option_value "$@")"
        shift 2
        ;;
    --secure-boot) secure_boot=1 && shift ;;
    --usb) usb=1 && shift ;;
    --dry-run) DRY_RUN=1 && shift ;;
    -h | --help) print_help "$0" && exit 0 ;;
    *) die "$EXIT_USAGE" "Unknown option: $1" ;;
    esac
done
[[ -n "$iso" ]] || die "$EXIT_USAGE" "--iso is required"
[[ -f "$iso" && -r "$iso" ]] || die "$EXIT_USAGE" "Cannot read the image $iso"
[[ "$firmware" =~ ^(bios|uefi)$ ]] || die "$EXIT_USAGE" "--firmware must be bios or uefi"
[[ "$secure_boot" == 0 || "$firmware" == uefi ]] || die "$EXIT_USAGE" "--secure-boot needs --firmware uefi"
[[ -z "$timeout" || "$timeout" =~ ^[1-9][0-9]{1,5}$ ]] ||
    die "$EXIT_USAGE" "--timeout must be a number of seconds, at least 10"

require_commands qemu-system-x86_64 python3 base64
iso="$(realpath -- "$iso")"
if [[ -z "$output" ]]; then
    output="$REPO_ROOT/build/boot-test/$firmware"
    [[ "$secure_boot" == 0 ]] || output+=-secure-boot
    [[ "$usb" == 0 ]] || output+=-usb
fi
output="$(realpath -m -- "$output")"
require_disk_space "$output" 200

# The device file can exist without being usable, so QEMU itself has to agree.
if echo quit | qemu-system-x86_64 -machine none,accel=kvm -nodefaults \
    -display none -monitor stdio >/dev/null 2>&1; then
    accelerator=kvm
    machine=q35,accel=kvm
    cpu=host
    : "${timeout:=900}"
    reserve=60
    settle=30
else
    accelerator=tcg
    machine=q35,accel=tcg
    # Emulated AVX makes Mesa's software renderer crash, and Plasma with it. This
    # model has none. With KVM the test uses the real CPU.
    cpu=Nehalem
    : "${timeout:=5400}"
    # Collecting takes minutes when every instruction is emulated.
    reserve=600
    settle=90
fi
((reserve <= timeout / 4)) || reserve=$((timeout / 4))
log_info "Accelerator: $accelerator, time limit $timeout seconds"

processors="$(nproc)"
((processors <= 4)) || processors=4

# QEMU reads two commas in an option value as one.
escaped() { printf '%s' "${1//,/,,}"; }

firmware_args=()
if [[ "$firmware" == uefi ]]; then
    code="$firmware_dir/OVMF_CODE_4M.fd"
    variables="$firmware_dir/OVMF_VARS_4M.fd"
    if [[ "$secure_boot" == 1 ]]; then
        code="$firmware_dir/OVMF_CODE_4M.secboot.fd"
        variables="$firmware_dir/OVMF_VARS_4M.ms.fd"
        machine+=,smm=on
        firmware_args+=(-global "driver=cfi.pflash01,property=secure,value=on")
    fi
    [[ -r "$code" && -r "$variables" ]] ||
        die "$EXIT_MISSING" "UEFI firmware is missing in $firmware_dir. Install the packages in tools/packages/vm.txt."
fi

# Credentials that systemd reads from SMBIOS type 11 in a virtual machine:
# systemd.extra-unit.* adds a unit, systemd.unit-dropin.* extends one.
credentials=()
# add_credential NAME: takes the value from standard input.
add_credential() {
    credentials+=(-smbios "type=11,value=io.systemd.credential.binary:$1=$(base64 --wrap=0)")
}

# Both units start early and survive a switch to emergency mode, so a broken
# boot gets reported too. They stay out of a systemd-based initrd.
unit_header='[Unit]
DefaultDependencies=no
IgnoreOnIsolate=yes
ConditionPathExists=!/etc/initrd-release
After=systemd-journald.service'

add_credential nexus-boot-test.collector <"$here/boot-image.guest.sh"
add_credential systemd.extra-unit.nexus-boot-test.service <<UNIT
$unit_header
Description=NEXUS OS boot test evidence

[Service]
Type=exec
ExecStart=/bin/bash /run/credentials/@system/nexus-boot-test.collector /dev/ttyS1 $(($(date +%s) + timeout - reserve)) $settle
UNIT
add_credential systemd.extra-unit.nexus-boot-test-journal.service <<UNIT
$unit_header
Description=NEXUS OS boot test journal

[Service]
Type=exec
ExecStart=/bin/bash -c 'stty -F /dev/ttyS0 raw -echo; exec journalctl -b -f -n all -o short-monotonic >/dev/ttyS0'
UNIT
add_credential systemd.unit-dropin.sysinit.target~nexus-boot-test <<UNIT
[Unit]
Wants=nexus-boot-test.service nexus-boot-test-journal.service
UNIT

temporary='<temporary folder>'
if [[ "$DRY_RUN" != 1 ]]; then
    # Short, because the path of a socket has a low length limit.
    temporary="$(mktemp -d)"
    trap 'rm -rf -- "${temporary:?}"' EXIT
fi
if [[ "$firmware" == uefi ]]; then
    firmware_args+=(
        -drive "if=pflash,unit=0,format=raw,readonly=on,file=$(escaped "$code")"
        -drive "if=pflash,unit=1,format=raw,file=$(escaped "$temporary/variables.fd")"
    )
fi

medium=(
    -drive "if=none,id=image,media=cdrom,format=raw,readonly=on,file=$(escaped "$iso")"
    -device "ide-cd,drive=image,bootindex=1"
)
if [[ "$usb" == 1 ]]; then
    medium=(
        -drive "if=none,id=image,format=raw,readonly=on,file=$(escaped "$iso")"
        -device "usb-storage,drive=image,bootindex=1,removable=on"
    )
fi

qemu=(
    qemu-system-x86_64
    -name nexus-boot-test
    -nodefaults -no-user-config
    -machine "$machine" -cpu "$cpu"
    -smp "$processors" -m 4096
    "${firmware_args[@]}"
    -device "virtio-vga,xres=1280,yres=800"
    -device qemu-xhci "${medium[@]}" -device usb-kbd -device usb-tablet
    -netdev "user,id=network,restrict=on" -device "virtio-net-pci,netdev=network,romfile="
    -audiodev "none,id=sound" -device intel-hda -device "hda-duplex,audiodev=sound"
    -rtc base=utc
    -serial "file:$(escaped "$output/serial.log")"
    -serial "file:$(escaped "$output/guest.log")"
    -display none
    -qmp "unix:$(escaped "$temporary/qmp"),server=on,wait=off"
    -no-reboot
    "${credentials[@]}"
)
if [[ "$DRY_RUN" == 1 ]]; then
    run "${qemu[@]}"
    exit 0
fi

mkdir -p -- "$output"
rm -rf -- "${output:?}/screens"
for name in summary.txt result.json desktop.png serial.log guest.log evidence.txt qemu.log qemu-command.txt; do
    rm -f -- "${output:?}/$name"
done
[[ "$firmware" == bios ]] || install -m 600 -- "$variables" "$temporary/variables.fd"
{ printf '%q ' "${qemu[@]}" && echo; } >"$output/qemu-command.txt"

status=0
python3 "$here/boot-image.py" --output "$output" --firmware "$firmware" \
    --secure-boot "$secure_boot" --accelerator "$accelerator" --image "$iso" \
    --timeout "$timeout" --socket "$temporary/qmp" -- "${qemu[@]}" || status=$?
log_info "Results are in $output"
exit "$status"
