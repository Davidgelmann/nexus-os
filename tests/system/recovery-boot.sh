#!/usr/bin/env bash
# Proves in a virtual machine that a broken update can be undone.
#
# Usage: tests/system/recovery-boot.sh [--initramfs-tools] [--keep DIR] PROGRAM
#
# PROGRAM is the built nexus-recoveryd. The test makes a small Ubuntu system on
# a Btrfs disk image with the layout of the installer and starts it in QEMU:
#
#   1  a package that destroys the initial RAM disk is installed with APT
#   2  the system does not start any more
#   3  the snapshot from before the update is started from the GRUB menu and
#      restored; right after that the power is cut
#   4  the restored system starts; another restore is requested and cancelled
#   5  PackageKit removes a package, which also makes one snapshot; a restore
#      is requested in the running system, with a normal restart
#   6  that system starts too
#
#   --initramfs-tools  make the initial RAM disk with it instead of dracut
#   --keep DIR         keep the disk image, the package cache and the logs in DIR
#   -h, --help         show this help
#
# Needs root, loop devices and mounts, so run it in a throw-away privileged
# container of Ubuntu 26.04 with the packages from recovery-boot.packages. Only
# image files that it creates are attached. Without KVM it takes about ten
# minutes.
#
# Environment:
#   NEXUS_TEST_MIRROR  Ubuntu archive, default http://archive.ubuntu.com/ubuntu
#
# Exit codes: 0 success or skipped, 1 failed, 2 usage, 3 missing command.
set -euo pipefail
tests="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=tools/lib/common.sh
source "$tests/../../tools/lib/common.sh"

keep=
tool=dracut
while [[ $# -gt 0 ]]; do
    case "$1" in
    --keep)
        keep="$(option_value "$@")"
        shift 2
        ;;
    --initramfs-tools) tool=initramfs-tools && shift ;;
    -h | --help) print_help "$0" && exit 0 ;;
    -*) die "$EXIT_USAGE" "Unknown option: $1" ;;
    *) break ;;
    esac
done
[[ $# -eq 1 && -x "$1" ]] || die "$EXIT_USAGE" "Give the path of the built nexus-recoveryd. See --help."
program="$(realpath -- "$1")"
# shellcheck source=iso/config/release.conf
source "$REPO_ROOT/iso/config/release.conf"
data="$REPO_ROOT/system/nexus-recovery/data"
mirror="${NEXUS_TEST_MIRROR:-http://archive.ubuntu.com/ubuntu}"

require_commands mmdebstrap mkfs.btrfs mkfs.vfat mcopy sfdisk losetup qemu-system-x86_64 python3 dpkg-deb
if [[ "$EUID" -ne 0 ]] || ! losetup --find >/dev/null 2>&1; then
    log_warn "SKIPPED: this test needs root and loop devices, see --help."
    exit 0
fi

umask 022
work="$(mktemp -d)"
loops=()
cleanup() {
    if mountpoint -q -- "$work/root"; then
        umount --recursive -- "$work/root" || true
    fi
    if mountpoint -q -- "$work/top"; then
        umount -- "$work/top" || true
    fi
    local loop
    for loop in "${loops[@]}"; do
        losetup --detach "$loop" || true
    done
    [[ -z "${link:-}" ]] || rm -f -- "$link"
    rm -rf --one-file-system -- "$work"
}
trap cleanup EXIT
results="${keep:-$work/results}"
mkdir -p -- "$results"
results="$(realpath -- "$results")"
image="$results/disk.img"
rootfs="$results/rootfs-$tool.tar"

if [[ ! -f "$rootfs" ]]; then
    log_info "Downloading and unpacking a small Ubuntu system"
    mmdebstrap --mode=root --variant=minbase --components=main,universe \
        --include="$(read_list "$tests/recovery-boot-guest.packages" | sed "s/^dracut\$/$tool/" | paste -sd,)" \
        "$UBUNTU_CODENAME" "$results/partial.tar" "$mirror"
    mv -- "$results/partial.tar" "$rootfs"
fi

log_info "Making the disk image"
rm -f -- "$image"
truncate -s 6G -- "$image"
sfdisk --quiet -- "$image" <<'END'
label: gpt
start=1MiB, size=256MiB, type=U
start=257MiB, size=5800MiB, type=L
END
efi="$(losetup --find --show --offset $((1024 * 1024)) --sizelimit $((256 * 1024 * 1024)) -- "$image")"
loops+=("$efi")
disk="$(losetup --find --show --offset $((257 * 1024 * 1024)) --sizelimit $((5800 * 1024 * 1024)) -- "$image")"
loops+=("$disk")
mkfs.vfat -F 32 "$efi" >/dev/null
mkfs.btrfs --quiet "$disk"
uuid="$(blkid -s UUID -o value "$disk")"
efi_uuid="$(blkid -s UUID -o value "$efi")"

mkdir -- "$work/top" "$work/root"
mount -t btrfs -o subvolid=5 "$disk" "$work/top"
btrfs --quiet subvolume create "$work/top/@"
btrfs --quiet subvolume create "$work/top/@home"
umount -- "$work/top"
root="$work/root"
mount -t btrfs -o subvol=@,compress=zstd:1 "$disk" "$root"
tar --extract --numeric-owner --xattrs --xattrs-include='*' -f "$rootfs" -C "$root"
mount -t btrfs -o subvol=@home "$disk" "$root/home"
mkdir -p -- "$root/boot/efi"
cat >"$root/etc/fstab" <<END
UUID=$uuid / btrfs defaults,subvol=@ 0 0
UUID=$uuid /home btrfs defaults,subvol=@home 0 0
UUID=$efi_uuid /boot/efi vfat umask=0077 0 1
END

# The files go where the package will put them.
install -D -m 755 -- "$program" "$root/usr/libexec/nexus-recovery/nexus-recoveryd"
install -D -m 755 -- "$data/apt-hook" "$root/usr/libexec/nexus-recovery/apt-hook"
install -D -m 755 -- "$data/initramfs-hook" "$root/usr/share/initramfs-tools/hooks/nexus-recovery"
install -D -m 755 -- "$data/initramfs-script" "$root/usr/share/initramfs-tools/scripts/local-bottom/nexus-recovery"
install -D -m 755 -t "$root/etc/grub.d" -- "$data/15_nexus-recovery"
install -D -m 644 -t "$root/etc/apt/apt.conf.d" -- "$data/80nexus-recovery"
install -D -m 644 -t "$root/etc/nexus" -- "$data/recovery.conf"
# The test counts snapshots, so it must see when APT calls the hook twice, and
# the small disk must not count as nearly full.
printf '%s\n' UpdateIntervalSeconds=0 MinFreeMiB=0 >>"$root/etc/nexus/recovery.conf"
install -D -m 644 -t "$root/usr/lib/systemd/system" -- "$data/nexus-recovery.service" "$data/nexus-recovery-update.service"
bus=io.github.davidgelmann.NexusRecovery1
install -D -m 644 -t "$root/usr/share/dbus-1/system.d" -- "$data/$bus.conf"
install -D -m 644 -t "$root/usr/share/dbus-1/system-services" -- "$data/$bus.service"
install -D -m 644 -t "$root/usr/share/polkit-1/actions" -- "$data/$bus.policy"

# The program that acts inside the virtual machine, and the bad update.
install -D -m 755 -- "$tests/recovery-boot-guest.sh" "$root/usr/local/bin/nexus-test"
cat >"$root/etc/systemd/system/nexus-test.service" <<'END'
[Unit]
After=multi-user.target dbus.service

[Service]
ExecStart=/usr/local/bin/nexus-test
StandardOutput=tty
StandardError=tty
TTYPath=/dev/ttyS0

[Install]
WantedBy=multi-user.target
END
mkdir -p -- "$work/bad/DEBIAN"
cat >"$work/bad/DEBIAN/control" <<'END'
Package: nexus-bad-update
Version: 1
Architecture: all
Maintainer: NEXUS OS test <test@localhost>
Description: Makes the system unable to start
END
cat >"$work/bad/DEBIAN/postinst" <<'END'
#!/bin/sh
set -e
echo bad >/etc/nexus-version
for file in /boot/initrd.img-*; do echo broken >"$file"; done
END
chmod 755 -- "$work/bad/DEBIAN/postinst"
dpkg-deb --root-owner-group --build "$work/bad" "$root/home/bad-update.deb" >/dev/null
sed -i 's/nexus-bad-update/nexus-good-update/' "$work/bad/DEBIAN/control"
rm -- "$work/bad/DEBIAN/postinst"
dpkg-deb --root-owner-group --build "$work/bad" "$root/home/good-update.deb" >/dev/null

echo nexus-test >"$root/etc/hostname"
echo good >"$root/etc/nexus-version"
echo 'letter' >"$root/home/letter"
cat >"$root/etc/default/grub" <<'END'
GRUB_DEFAULT=0
GRUB_TIMEOUT=10
GRUB_RECORDFAIL_TIMEOUT=10
GRUB_DISTRIBUTOR="NEXUS OS"
GRUB_CMDLINE_LINUX_DEFAULT=""
GRUB_CMDLINE_LINUX="console=ttyS0 panic=0"
GRUB_TERMINAL=serial
GRUB_SERIAL_COMMAND="serial --unit=0 --speed=115200"
GRUB_DISABLE_OS_PROBER=true
END

log_info "Installing the boot loader"
for folder in dev proc sys; do
    mount --rbind "/$folder" "$root/$folder"
    mount --make-rslave "$root/$folder"
done
# Without udev, grub-mkconfig would write the name of the loop device.
if [[ ! -e "/dev/disk/by-uuid/$uuid" ]]; then
    mkdir -p /dev/disk/by-uuid
    link="/dev/disk/by-uuid/$uuid"
    ln -s -- "$disk" "$link"
fi
chroot "$root" systemctl enable --quiet nexus-test.service
# The kernel needs an initial RAM disk for other hardware than this machine.
kernels=("$root"/boot/vmlinuz-*)
kernel="${kernels[0]##*/vmlinuz-}"
if [[ "$tool" == dracut ]]; then
    echo 'hostonly="no"' >"$root/etc/dracut.conf.d/90-test.conf"
    chroot "$root" dracut --quiet --force "/boot/initrd.img-$kernel" "$kernel"
else
    chroot "$root" update-initramfs -c -k "$kernel"
fi
# This does what grub-install does with the signed files, because grub-install
# needs a mounted FAT file system, which not every build machine has.
mkdir -p -- "$root/boot/grub" "$work/efi/EFI/BOOT" "$work/efi/EFI/ubuntu"
cp -r -- "$root/usr/lib/grub/x86_64-efi" "$root/boot/grub/"
# The name without the suffix is an absolute link, which only works inside.
cp -- "$root/usr/lib/shim/shimx64.efi.signed.latest" "$work/efi/EFI/BOOT/BOOTX64.EFI"
cp -- "$root/usr/lib/grub/x86_64-efi-signed/grubx64.efi.signed" "$work/efi/EFI/BOOT/grubx64.efi"
cat >"$work/efi/EFI/ubuntu/grub.cfg" <<END
search.fs_uuid $uuid root
set prefix=(\$root)'/@/boot/grub'
configfile \$prefix/grub.cfg
END
mcopy -i "$efi" -s "$work/efi/EFI" ::
chroot "$root" grub-mkconfig -o /boot/grub/grub.cfg
grep -q nexus-snapshots "$root/boot/grub/grub.cfg" ||
    die "$EXIT_FAILURE" "The GRUB menu does not include the snapshots."
cp -- "$root/boot/grub/grub.cfg" "$results/"
umount --recursive -- "$root"

log_info "Starting the virtual machine"
cp -- /usr/share/OVMF/OVMF_VARS_4M.fd "$results/efi-variables.fd"
python3 -I "$tests/recovery-boot.py" "$image" "$results/efi-variables.fd" "$results/grub.cfg" "$results/console.log"
log_info "PASS: the broken update was undone"
