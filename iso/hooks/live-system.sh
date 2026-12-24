#!/usr/bin/env bash
# Turns the installed packages into the NEXUS OS live system. mmdebstrap runs
# this as its last customize hook, outside the root filesystem.
#
# Usage: iso/hooks/live-system.sh ROOT
#
# Environment, set by iso/build.sh:
#   NEXUS_ISO_TREE  existing folder that receives the files for the ISO:
#                   kernel, initramfs, boot loaders and the package manifest
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/../../tools/lib/common.sh"

[[ $# -eq 1 && -d "$1/usr" ]] || die "$EXIT_USAGE" "ROOT is not a root filesystem"
root="$1"
tree="${NEXUS_ISO_TREE:?}"

# Copies file by file, because the modes in a checkout depend on the umask of
# whoever made it.
while IFS= read -r -d '' file; do
    mode=644
    [[ -x "$REPO_ROOT/iso/includes/$file" ]] && mode=755
    # netplan warns about configuration that other users can read.
    [[ "$file" == etc/netplan/* ]] && mode=600
    install -D -m "$mode" -- "$REPO_ROOT/iso/includes/$file" "$root/$file"
done < <(cd -- "$REPO_ROOT/iso/includes" && find . -type f -printf '%P\0' | sort -z)

# Steam and many games are 32-bit programs. This is the last step that could
# install packages, so none of them comes from i386. The installer copies this
# system, so installed ones have the architecture too.
chroot "$root" dpkg --add-architecture i386

# Drop the snapshot, which only the build uses, and everything downloaded from it.
rm -f -- "$root/etc/apt/sources.list"
rm -rf -- "$root"/var/lib/apt/lists/* "$root"/var/cache/apt/{*.bin,archives/*.deb}

# No state of the build host. casper writes the host name at boot, and
# systemd-resolved the DNS servers.
# The systemd-resolved package keeps a copy of the build host's resolv.conf.
rm -f -- "$root/etc/hostname" "$root/etc/.resolv.conf.systemd-resolved.bak"
ln -sfn ../run/systemd/resolve/stub-resolv.conf "$root/etc/resolv.conf"

# Registers Flathub from the file in nexus-services. Needs no network.
if [[ -x "$root/usr/bin/flatpak" ]]; then
    chroot "$root" flatpak --system remotes
fi

chroot "$root" locale-gen en_US.UTF-8
chroot "$root" update-locale LANG=en_US.UTF-8

# NetworkManager is in charge, and waiting for networkd would delay the start.
chroot "$root" systemctl disable systemd-networkd.service systemd-networkd-wait-online.service

# The first initramfs was built while packages were still being installed. This
# one has the final casper settings and splash theme.
kernels=("$root"/boot/vmlinuz-*)
[[ ${#kernels[@]} -eq 1 && -f "${kernels[0]}" ]] || die "$EXIT_FAILURE" "Expected one kernel, found: ${kernels[*]}"
version="${kernels[0]##*/vmlinuz-}"
rm -f -- "$root/boot/initrd.img-$version"
chroot "$root" update-initramfs -c -k "$version"

mkdir -p -- "$tree"/{casper,EFI/BOOT,boot/grub/{i386-pc,fonts}}
install -m 644 -- "${kernels[0]}" "$tree/casper/vmlinuz"
# Not kept in the root filesystem: it is large and only fits the live session.
# An installer has to create one for the installed system.
install -m 644 -- "$root/boot/initrd.img-$version" "$tree/casper/initrd"
rm -f -- "$root/boot/initrd.img-$version"

# UEFI: shim starts grubx64.efi from its own folder. gcdx64 is the signed GRUB
# made for removable media, which looks for /.disk/info and /boot/grub/grub.cfg.
install -m 644 -- "$root/usr/lib/shim/shimx64.efi.signed.latest" "$tree/EFI/BOOT/BOOTX64.EFI"
install -m 644 -- "$root/usr/lib/shim/mmx64.efi" "$tree/EFI/BOOT/mmx64.efi"
install -m 644 -- "$root/usr/lib/grub/x86_64-efi-signed/gcdx64.efi.signed" "$tree/EFI/BOOT/grubx64.efi"

# BIOS: built with the pinned GRUB in the root filesystem, not the build host's.
chroot "$root" grub-mkimage --format=i386-pc-eltorito --prefix=/boot/grub \
    --output=/boot/eltorito.img biosdisk iso9660 part_gpt part_msdos
mv -- "$root/boot/eltorito.img" "$tree/boot/grub/i386-pc/eltorito.img"
install -m 644 -- "$root"/usr/lib/grub/i386-pc/*.{mod,lst} "$tree/boot/grub/i386-pc/"
install -m 644 -- "$root/usr/lib/grub/i386-pc/boot_hybrid.img" "$tree/../boot_hybrid.img"
install -m 644 -- "$root/usr/share/grub/unicode.pf2" "$tree/boot/grub/fonts/"
if [[ -d "$root/usr/share/nexus/grub/theme" ]]; then
    mkdir -p -- "$tree/boot/grub/themes"
    cp -rL --no-preserve=all -- "$root/usr/share/nexus/grub/theme" "$tree/boot/grub/themes/nexus"
fi

chroot "$root" dpkg-query -W >"$tree/casper/filesystem.manifest"

# A private key made during the build would be public and the same everywhere.
# casper and ssl-cert.service create one when the system starts.
rm -f -- "$root/etc/ssl/private/ssl-cert-snakeoil.key" "$root/etc/ssl/certs/ssl-cert-snakeoil.pem"
find "$root/etc/ssl/certs" -type l -lname ssl-cert-snakeoil.pem -delete

# Caches and logs that differ between builds. The system recreates them.
find "$root/var/log" -type f -delete
rm -rf -- "$root"/var/cache/{fontconfig,ldconfig,man,swcatalog}/* "$root"/tmp/* "$root"/var/tmp/*
rm -f -- "$root"/var/cache/debconf/*-old "$root"/var/lib/dpkg/*-old "$root"/etc/{passwd,group,shadow,gshadow,subuid,subgid}-
rm -f -- "$root/var/lib/systemd/random-seed"
