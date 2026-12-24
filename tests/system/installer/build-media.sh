#!/usr/bin/env bash
# Builds the media for the installer tests, inside the container that run.sh
# starts: a small Ubuntu live image with Calamares and nexus-installer, the
# tools disk for the test driver, and the disk with another operating system.
#
# Usage: tests/system/installer/build-media.sh --work DIR [--deb FILE | --iso FILE]
#
#   --work DIR  where to keep caches and results
#   --deb FILE  nexus-installer package to put in the test image
#   --iso FILE  use this live image and build only the other media
#   -h, --help  show this help
#
# Environment:
#   NEXUS_TEST_MIRROR  Ubuntu archive to use, default http://archive.ubuntu.com/ubuntu
#
# Only files below DIR are written. No disk of this machine is touched.
#
# Exit codes: 0 success, 1 build failed, 2 usage, 3 missing command,
# 5 not enough disk space.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/../../../tools/lib/common.sh"
# shellcheck source=iso/config/release.conf
source "$REPO_ROOT/iso/config/release.conf"

here="$REPO_ROOT/tests/system/installer"
work=''
deb=''
iso=''
while [[ $# -gt 0 ]]; do
    case "$1" in
    --work) work="$(option_value "$@")" && shift 2 ;;
    --deb) deb="$(option_value "$@")" && shift 2 ;;
    --iso) iso="$(option_value "$@")" && shift 2 ;;
    -h | --help) print_help "$0" && exit 0 ;;
    *) die "$EXIT_USAGE" "Unknown option: $1" ;;
    esac
done
[[ -n "$work" ]] || die "$EXIT_USAGE" "--work is required"
[[ -n "$deb" || -n "$iso" ]] || die "$EXIT_USAGE" "Give --deb or --iso"
require_commands mmdebstrap mksquashfs xorriso mke2fs sgdisk mformat grub-mkstandalone
mkdir -p -- "$work/cache"
work="$(realpath -- "$work")"
require_disk_space "$work" 10240

mirror="${NEXUS_TEST_MIRROR:-http://archive.ubuntu.com/ubuntu}"
export TMPDIR="$work"
scratch="$(mktemp -d)"
chmod 755 "$scratch"
trap 'rm -rf --one-file-system -- "$scratch"' EXIT

# Raise this to rebuild cached systems after a change to the build steps below.
readonly RECIPE=1

# digest FILE...: names a cache entry after its inputs.
digest() { { echo "$RECIPE $mirror" && sha256sum -- "$@"; } | sha256sum | cut -c1-12; }

# bootstrap NAME: creates cache/NAME-HASH.tar from packages-NAME.txt, unless an
# archive for the same package list exists. Prints its path.
bootstrap() {
    local list="$here/packages-$1.txt" hash archive
    hash="$(digest "$list")"
    archive="$work/cache/$1-$hash.tar"
    if [[ ! -e "$archive" ]]; then
        log_info "Building the $1 system" >&2
        local sources=() suite
        for suite in "$UBUNTU_CODENAME" "$UBUNTU_CODENAME-updates" "$UBUNTU_CODENAME-security"; do
            sources+=("deb [signed-by=/usr/share/keyrings/ubuntu-archive-keyring.gpg] $mirror $suite ${COMPONENTS//,/ }")
        done
        # Without the preseed, grub-pc refuses to install where it finds no disk.
        # shellcheck disable=SC2016 # expanded by the hook's shell
        mmdebstrap --mode=root --variant=minbase \
            --include="$(read_list "$list" | paste -sd,)" \
            --essential-hook='echo "grub-pc grub-pc/install_devices_empty boolean true" | chroot "$1" debconf-set-selections' \
            --customize-hook='rm -f -- "$1/etc/hostname" "$1/etc/resolv.conf"' \
            "$UBUNTU_CODENAME" "$archive.partial.tar" "${sources[@]}" >&2
        mv -- "$archive.partial.tar" "$archive"
    fi
    printf '%s\n' "$archive"
}

build_live() {
    local archive="$1" tree="$scratch/live" out="$work/live.iso" stamp
    stamp="$(digest "$archive" "$deb")"
    if [[ -e "$out" && "$(cat -- "$work/live.stamp" 2>/dev/null)" == "$stamp" ]]; then
        return
    fi
    log_info "Building the live image with $(basename -- "$deb")"
    mkdir -p -- "$tree" "$scratch/iso/casper" "$scratch/iso/.disk"
    tar -C "$tree" -xpf "$archive"
    cp -- "$deb" "$tree/tmp/nexus-installer.deb"
    cp -- /etc/resolv.conf "$tree/etc/resolv.conf"
    mount -t proc proc "$tree/proc"
    chroot "$tree" apt-get update -qq || true
    chroot "$tree" env DEBIAN_FRONTEND=noninteractive \
        apt-get install -y -q --no-install-recommends /tmp/nexus-installer.deb || {
        umount "$tree/proc"
        die "$EXIT_FAILURE" "nexus-installer does not install"
    }
    umount "$tree/proc"
    rm -rf -- "$tree"/tmp/* "$tree"/var/lib/apt/lists/* "$tree"/var/cache/apt/*.bin \
        "$tree"/var/cache/apt/archives/*.deb "$tree/etc/resolv.conf"
    ln -s ../run/systemd/resolve/stub-resolv.conf "$tree/etc/resolv.conf"
    cp -L -- "$tree/boot/vmlinuz" "$scratch/iso/casper/vmlinuz"
    cp -L -- "$tree/boot/initrd.img" "$scratch/iso/casper/initrd"
    mksquashfs "$tree" "$scratch/iso/casper/filesystem.squashfs" \
        -comp zstd -Xcompression-level 6 -noappend -no-progress -quiet
    echo "NEXUS installer test image" >"$scratch/iso/.disk/info"
    xorriso -as mkisofs -quiet -iso-level 3 -r -V NEXUSTESTLIVE -o "$out.partial" "$scratch/iso"
    mv -- "$out.partial" "$out"
    printf '%s\n' "$stamp" >"$work/live.stamp"
}

# The test driver and the packages it needs, as a disc of its own, so that the
# image under test stays unchanged.
build_tools() {
    local archive="$1" tree="$scratch/tools" hash tar
    hash="$(digest "$archive" "$here/packages-tools.txt")"
    tar="$work/cache/tools-$hash.tar"
    if [[ ! -e "$tar" ]]; then
        log_info "Collecting the test driver's packages"
        mkdir -p -- "$tree" "$scratch/tools-root"
        tar -C "$tree" -xpf "$archive"
        cp -- /etc/resolv.conf "$tree/etc/resolv.conf"
        chroot "$tree" apt-get update -qq
        mapfile -t packages < <(read_list "$here/packages-tools.txt")
        chroot "$tree" apt-get install -y -q --no-install-recommends --download-only "${packages[@]}"
        local file
        for file in "$tree"/var/cache/apt/archives/*.deb; do
            dpkg-deb --fsys-tarfile "$file" | tar -C "$scratch/tools-root" -x
        done
        tar -C "$scratch/tools-root" --owner=0 --group=0 -cf "$tar.partial" .
        mv -- "$tar.partial" "$tar"
    fi
    mkdir -p -- "$scratch/disc"
    cp -- "$tar" "$scratch/disc/tools.tar"
    cp -- "$here"/guest/* "$scratch/disc/"
    xorriso -as mkisofs -quiet -r -V NEXUSTOOLS -o "$work/tools.iso.partial" "$scratch/disc"
    mv -- "$work/tools.iso.partial" "$work/tools.iso"
}

# A disk with an independent, bootable system: 512 MiB EFI partition and an ext4
# partition that fills the rest. Built from files, without loop devices.
build_other() {
    local archive="$1" tree="$scratch/other" out="$work/other.raw" stamp
    stamp="$(digest "$archive")"
    if [[ -e "$out" && "$(cat -- "$work/other.stamp" 2>/dev/null)" == "$stamp" ]]; then
        return
    fi
    log_info "Building the disk with another operating system"
    local esp="$scratch/esp.img" root="$scratch/root.img" uuid=0e57ae5e-0000-4000-8000-00000000074e
    mkdir -p -- "$tree"
    tar -C "$tree" -xpf "$archive"
    mkdir -p -- "$tree/srv/data" "$tree/boot/efi" "$tree/boot/grub"
    head -c 64M /dev/urandom >"$tree/srv/data/blob"
    (cd -- "$tree/srv/data" && sha256sum blob >SHA256SUMS)
    printf 'NAME="Other Linux"\nID=other\nPRETTY_NAME="Other Linux 1.0"\nVERSION_ID="1.0"\n' >"$tree/etc/os-release"
    rm -f -- "$tree/etc/lsb-release" "$tree/usr/lib/os-release" "$tree/etc/debian_version"
    echo otherlinux >"$tree/etc/hostname"
    printf 'UUID=%s / ext4 defaults 0 1\nLABEL=OTHERESP /boot/efi vfat umask=0077 0 1\n' "$uuid" >"$tree/etc/fstab"
    cat >"$tree/boot/grub/grub.cfg" <<EOF
set timeout=2
menuentry "Other Linux" {
    search --no-floppy --fs-uuid --set=root $uuid
    linux /boot/vmlinuz root=UUID=$uuid ro console=ttyS0
    initrd /boot/initrd.img
}
EOF
    truncate -s 512M "$esp"
    mformat -i "$esp" -F -v OTHERESP ::
    printf 'search --no-floppy --fs-uuid --set=root %s\nset prefix=($root)/boot/grub\nconfigfile $prefix/grub.cfg\n' "$uuid" >"$scratch/stub.cfg"
    grub-mkstandalone -O x86_64-efi -o "$scratch/grubx64.efi" "boot/grub/grub.cfg=$scratch/stub.cfg"
    mmd -i "$esp" ::/EFI ::/EFI/other ::/EFI/BOOT
    mcopy -i "$esp" "$scratch/grubx64.efi" ::/EFI/other/grubx64.efi
    mcopy -i "$esp" "$scratch/grubx64.efi" ::/EFI/BOOT/BOOTX64.EFI
    # 40 GiB disk. The ext4 partition ends 1 MiB before the backup table.
    local total=$((40 * 1024)) start=513
    truncate -s "$((total - start - 1))M" "$root"
    mke2fs -q -t ext4 -L otherroot -U "$uuid" -d "$tree" "$root"
    truncate -s "${total}M" "$out.partial"
    sgdisk -n "1:1M:+512M" -t 1:ef00 -c 1:"EFI" \
        -n "2:${start}M:$((total - 1))M" -t 2:8300 -c 2:"other" "$out.partial" >/dev/null
    dd if="$esp" of="$out.partial" bs=1M seek=1 conv=notrunc,sparse status=none
    dd if="$root" of="$out.partial" bs=1M seek="$start" conv=notrunc,sparse status=none
    mv -- "$out.partial" "$out"
    printf '%s\n' "$stamp" >"$work/other.stamp"
}

live_archive="$(bootstrap live)"
other_archive="$(bootstrap other)"
if [[ -n "$iso" ]]; then
    log_info "Using the live image $iso"
else
    build_live "$live_archive"
fi
build_tools "$live_archive"
# The first link of the Secure Boot chain when QEMU starts the kernel itself.
tar -xOf "$live_archive" ./usr/lib/shim/shimx64.efi.signed.latest >"$work/shimx64.efi" 2>/dev/null ||
    die "$EXIT_FAILURE" "The live system has no signed shim"
build_other "$other_archive"
log_info "Test media are ready in $work"
