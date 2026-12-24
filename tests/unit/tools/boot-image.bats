#!/usr/bin/env bats
# Behaviour of tests/iso/boot-image.sh that needs no virtual machine.

setup() {
    ROOT="$(cd "$BATS_TEST_DIRNAME/../../.." && pwd)"
    SCRIPT="$ROOT/tests/iso/boot-image.sh"
    MOCKS="$BATS_TEST_TMPDIR/mocks"
    OUT="$BATS_TEST_TMPDIR/out"
    ISO="$BATS_TEST_TMPDIR/a, b.iso"
    export NEXUS_OVMF_DIR="$BATS_TEST_TMPDIR/ovmf"
    mkdir -p "$MOCKS" "$NEXUS_OVMF_DIR"
    touch "$ISO" "$NEXUS_OVMF_DIR"/OVMF_{CODE,VARS}_4M{,.secboot,.ms}.fd
    mock_qemu 1 1
    PATH="$MOCKS:$PATH"
}

# mock_qemu PROBE_STATUS RUN_STATUS: QEMU that answers the check for KVM and a
# real start with these exit codes.
mock_qemu() {
    printf '#!/bin/sh\necho "mock QEMU"\n[ "$2" = none,accel=kvm ] && exit %s\nexit %s\n' "$1" "$2" \
        >"$MOCKS/qemu-system-x86_64"
    chmod +x "$MOCKS/qemu-system-x86_64"
}

@test "boot test prints help and rejects wrong arguments" {
    run "$SCRIPT" --help
    [ "$status" -eq 0 ]
    [[ "$output" == *"Usage: tests/iso/boot-image.sh"* ]]
    for arguments in "--no-such-option" "--iso" "--firmware bios" "--iso /no/such.iso --firmware bios" \
        "--iso $SCRIPT" "--iso $SCRIPT --firmware coreboot" "--iso $SCRIPT --firmware bios --secure-boot" \
        "--iso $SCRIPT --firmware bios --timeout soon"; do
        # shellcheck disable=SC2086 # split on purpose
        run "$SCRIPT" $arguments
        [ "$status" -eq 2 ]
    done
}

@test "boot test uses KVM only when QEMU can, and says so" {
    run "$SCRIPT" --iso "$ISO" --firmware bios --output "$OUT" --dry-run
    [ "$status" -eq 0 ]
    [[ "$output" == *"Accelerator: tcg"*"accel=tcg"* ]]
    mock_qemu 0 1
    run "$SCRIPT" --iso "$ISO" --firmware bios --output "$OUT" --dry-run
    [ "$status" -eq 0 ]
    [[ "$output" == *"Accelerator: kvm"*"accel=kvm"* ]]
    [ ! -e "$OUT" ]
}

@test "boot test boots the image itself, read-only, without a kernel option" {
    run "$SCRIPT" --iso "$ISO" --firmware uefi --output "$OUT" --dry-run
    [ "$status" -eq 0 ]
    # Without the backslashes that quote the command for a shell.
    [[ "${output//\\/}" == *"media=cdrom,format=raw,readonly=on,file=$BATS_TEST_TMPDIR/a,, b.iso"* ]]
    [[ "$output" == *"OVMF_CODE_4M.fd"* ]]
    ! grep -Eq -- ' -(kernel|initrd|append) ' <<<"$output"
}

@test "boot test can attach the image as a USB stick" {
    run "$SCRIPT" --iso "$ISO" --firmware bios --usb --output "$OUT" --dry-run
    [ "$status" -eq 0 ]
    [[ "$output" == *usb-storage* && "$output" != *ide-cd* ]]
}

@test "boot test uses the locked firmware for Secure Boot" {
    run "$SCRIPT" --iso "$ISO" --firmware uefi --secure-boot --output "$OUT" --dry-run
    [ "$status" -eq 0 ]
    [[ "$output" == *"smm=on"*"OVMF_CODE_4M.secboot.fd"* ]]
}

@test "boot test names missing UEFI firmware" {
    NEXUS_OVMF_DIR=/no/such/folder run "$SCRIPT" --iso "$ISO" --firmware uefi --dry-run
    [ "$status" -eq 3 ]
    [[ "$output" == *"vm.txt"* ]]
}

@test "boot test reports a failed QEMU and replaces only its own results" {
    mkdir -p "$OUT/screens"
    touch "$OUT/desktop.png" "$OUT/screens/00000s.png" "$OUT/keep"
    run "$SCRIPT" --iso "$ISO" --firmware bios --output "$OUT"
    [ "$status" -eq 8 ]
    [[ "$output" == *"QEMU did not start. mock QEMU"* ]]
    grep -q '"verdict": "error"' "$OUT/result.json"
    [ -s "$OUT/summary.txt" ]
    [ -e "$OUT/keep" ]
    [ ! -e "$OUT/desktop.png" ]
    [ ! -e "$OUT/screens/00000s.png" ]
}

@test "boot test judges reports and screenshots correctly" {
    run python3 -B "$BATS_TEST_DIRNAME/test_boot_image.py"
    echo "$output"
    [ "$status" -eq 0 ]
}
