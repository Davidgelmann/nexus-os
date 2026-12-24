#!/usr/bin/env bash
# Packs a root filesystem archive and the boot files into a bootable hybrid ISO.
# Called by iso/build.sh, which also sets SOURCE_DATE_EPOCH.
#
# Usage: iso/scripts/assemble-iso.sh WORK_DIR OUTPUT_FILE
#
# WORK_DIR must contain:
#   rootfs.tar       the live root filesystem
#   boot_hybrid.img  GRUB's boot sector for USB sticks and disks
#   tree/            the files that iso/hooks/live-system.sh collected
#
# The image starts in four ways: as a CD or as a disk, each with BIOS or UEFI.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/../../tools/lib/common.sh"
# shellcheck source=iso/config/release.conf
source "$REPO_ROOT/iso/config/release.conf"

[[ $# -eq 2 ]] || die "$EXIT_USAGE" "Usage: assemble-iso.sh WORK_DIR OUTPUT_FILE"
work="$1"
iso="$2"
tree="$work/tree"
: "${SOURCE_DATE_EPOCH:?}"

# mksquashfs reads the archive in its order, which mmdebstrap sorts, and limits
# all times to SOURCE_DATE_EPOCH. It ignores the archive's entry for the root
# folder, and would make that writable for everybody by default.
log_info "Compressing the root filesystem"
mksquashfs - "$tree/casper/filesystem.squashfs" -tar -comp zstd -Xcompression-level 15 \
    -b 1M -root-mode 755 -root-uid 0 -root-gid 0 -root-time "$SOURCE_DATE_EPOCH" -no-progress -quiet <"$work/rootfs.tar"
rm -f -- "$work/rootfs.tar"

mkdir -- "$tree/.disk"
# Every different system gets its own UUID, and the same one always the same.
medium_uuid="$(sha256sum -- "$tree/casper/filesystem.squashfs" |
    sed -E 's/^(.{8})(.{4})(.{4})(.{4})(.{12}).*/\1-\2-\3-\4-\5/')"
printf '%s\n' "$medium_uuid" >"$tree/.disk/casper-uuid-generic"
sed "s/@MEDIUM_UUID@/$medium_uuid/" -- "$REPO_ROOT/iso/config/grub.cfg" >"$tree/boot/grub/grub.cfg"
printf 'NEXUS OS %s - %s (%s)\n' "$(<"$REPO_ROOT/VERSION")" "$ARCHITECTURE" "${SNAPSHOT:0:8}" >"$tree/.disk/info"

# The EFI system partition. The same files are also in the ISO's own tree, for
# tools that copy the files to a FAT stick.
esp="$work/efi.img"
mkfs.vfat -C -n NEXUS_EFI -i "$(printf '%08x' "$SOURCE_DATE_EPOCH")" --invariant "$esp" 8192 >/dev/null
find "$tree/EFI" -exec touch --no-dereference --date="@$SOURCE_DATE_EPOCH" -- {} +
mcopy -s -m -i "$esp" "$tree/EFI" ::/

# casper-md5check reads this. The two files left out are changed or created by
# xorriso.
(cd -- "$tree" && find . -type f ! -name eltorito.img -print0 | sort -z | xargs -0 md5sum -- >"$work/md5sum.txt")
mv -- "$work/md5sum.txt" "$tree/md5sum.txt"

find "$tree" -exec chmod u=rwX,go=rX -- {} +
find "$tree" -exec touch --no-dereference --date="@$SOURCE_DATE_EPOCH" -- {} +

# SOURCE_DATE_EPOCH makes xorriso derive the volume dates, the UUIDs and the
# disk and partition GUIDs from that time.
log_info "Writing the ISO"
xorriso -as mkisofs \
    -quiet -r -J -joliet-long -iso-level 3 \
    -V NEXUS_OS -A "NEXUS OS" \
    -partition_offset 16 \
    --grub2-mbr "$work/boot_hybrid.img" --protective-msdos-label \
    -append_partition 2 0xef "$esp" -appended_part_as_gpt \
    -c /boot.catalog \
    -b /boot/grub/i386-pc/eltorito.img -no-emul-boot -boot-load-size 4 -boot-info-table --grub2-boot-info \
    -eltorito-alt-boot -e '--interval:appended_partition_2:all::' -no-emul-boot \
    -o "$iso" "$tree"
