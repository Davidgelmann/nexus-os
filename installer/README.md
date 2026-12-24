# Installer

The reasoning and the known compatibility problems are in
[decision 0004](../docs/decisions/0004-installer.md). What people should expect
is in [INSTALLATION.md](../docs/INSTALLATION.md).

## Purpose

Puts NEXUS OS from the live image on a disk, with NEXUS branding. The installer
is Calamares with NEXUS settings. It is not a separate program.

**Rule:** the installer never writes to a disk before the person has reviewed
a summary and confirmed it. Tests use virtual disks only.

## Architecture

| Folder | Content | Installed to |
| --- | --- | --- |
| `calamares/` | `settings.conf`: pages and order of steps | `/etc/calamares` |
| `configuration/` | Settings for each Calamares module | `/etc/calamares/modules` |
| `modules/` | Own modules, only where the packaged ones fall short | Calamares' module folder |
| `branding/` | Name, colours, pictures and slideshow | `/etc/calamares/branding/nexus` |
| `launcher/` | Start command, menu entry and permission rule | `/usr` |

`build-package.sh` makes the Debian package `nexus-installer` from these
folders. The package belongs in the live image. The installer removes it from
the installed system.

The installer copies `/cdrom/casper/filesystem.squashfs` to the disk and then
sets up mounts, users, language, start image and GRUB. No step needs a network.

Default layout when the whole disk is used:

| Part | Mounted at | Note |
| --- | --- | --- |
| EFI partition, FAT32 | `/boot/efi` | UEFI only |
| Btrfs, subvolume `@` | `/` | Includes `/boot` |
| Btrfs, subvolume `@home` | `/home` | |
| Btrfs, subvolume `@swap` | `/swap` | Only with a swap file |

The name `@nexus-snapshots` is reserved for the update service. The installer
does not create it.

## Dependencies

- In the live image: Calamares 3.3.14 and the packages that `nexus-installer`
  depends on
- In the installed system: a kernel, `initramfs-tools`,
  `cryptsetup-initramfs`, `btrfs-progs`, `grub-pc`, `grub-efi-amd64-signed` and
  `shim-signed`

## Build

```sh
tools/container.sh installer/build-package.sh
```

## Test

Settings checks: TODO-RESULT, command to be added.

Installations in virtual machines are in
[`tests/system/installer`](../tests/system/installer). They only use disk image
files that they create themselves.

| Test | Result |
| --- | --- |
| Whole disk, UEFI | TODO-RESULT |
| Whole disk, BIOS | TODO-RESULT |
| Whole disk, encrypted | TODO-RESULT |
| Beside another system | TODO-RESULT |
| Secure Boot on | TODO-RESULT |

## Known limitations

- With encryption, the passphrase prompt at start uses the US keyboard layout,
  and LUKS1 protects weak passphrases less well than LUKS2.
- Installing beside Ubuntu, or a system based on it, replaces its entry in the
  firmware's boot menu.
- LVM and RAID are not offered or tested.
- An ext4 installation, or one with a separate `/boot`, cannot use system
  snapshots.
- No installation on real hardware has been tested.
