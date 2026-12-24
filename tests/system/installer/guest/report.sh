#!/bin/sh
# Runs once in the installed system, which boots without any test media.
# vmtest.py hands it over through the virtual firmware. Prints what the host
# checks to the second serial port, then switches the machine off.
[ "$(cat /sys/class/dmi/id/sys_vendor)" = QEMU ] || exit 1
exec >/dev/ttyS1 2>&1
stty -opost </dev/ttyS1
section() { printf '\n@@%s\n' "$1"; }
state="$(timeout 300 systemctl is-system-running --wait)"
printf '\n@@BEGIN\n'
section os && . /etc/os-release && echo "$PRETTY_NAME"
section state && echo "$state" && systemctl --failed --no-legend --plain
section cmdline && cat /proc/cmdline
section mounts && findmnt -rn -o TARGET,SOURCE,FSTYPE,OPTIONS --real
section fstab && grep -v '^#' /etc/fstab
section crypttab && grep -v '^#' /etc/crypttab
section swap && swapon --noheadings --show=NAME,TYPE,SIZE
section lsblk && lsblk -rn -o NAME,TYPE,FSTYPE,SIZE,LABEL
section subvolumes && btrfs subvolume list / 2>/dev/null
section firmware && if [ -d /sys/firmware/efi ]; then echo uefi; else echo bios; fi
section secureboot && mokutil --sb-state
section efibootmgr && efibootmgr
section user && id tester
section hostname && cat /etc/hostname
section shadow && awk -F: '{print $1, substr($2, 1, 3)}' /etc/shadow | grep -E '^(root|tester) '
section packages && dpkg-query -W -f '${Package} ${Status}\n' nexus-installer calamares casper grub-pc-bin grub-efi-amd64-signed shim-signed 2>/dev/null
section dpkg && dpkg --audit
section apt && grep -rhE '^(deb|URIs|Suites|Components)' /etc/apt/sources.list /etc/apt/sources.list.d 2>/dev/null
section boot && stat -c '%a %U %s %n' /boot/vmlinuz-* /boot/initrd.img-* /crypto_keyfile.bin 2>/dev/null
section grubmenu && grep -E '^(menuentry|submenu) ' /boot/grub/grub.cfg | cut -d "'" -f 2
# What an update of the GRUB package does.
section grubupdate && [ -d /sys/firmware/efi ] && [ -x /usr/lib/grub/grub-multi-install ] && dpkg-reconfigure -f noninteractive grub-efi-amd64-signed
section efi && ls -1 /boot/efi/EFI 2>/dev/null
section machineid && cat /etc/machine-id
section timezone && readlink /etc/localtime
section data && [ -d /srv/data ] && cd /srv/data && sha256sum -c SHA256SUMS
printf '\n@@END\n'
sync
systemctl poweroff --force
