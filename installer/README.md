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
| `calamares-package/` | Builds Ubuntu's Calamares with one NEXUS patch | |
| `launcher/` | Start command, menu entry and permission rule | `/usr` |

`build-package.sh` makes the Debian package `nexus-installer` from these
folders. The package belongs in the live image. The installer removes it from
the installed system.

The first step after the confirmation reads the whole image and compares it with
`md5sum.txt` on the medium, so a damaged USB stick is found before the disk
changes.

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
tools/container.sh --iso installer/calamares-package/build.sh
```

Both write to `build/packages`. The second one needs about 8 minutes and
network access. Without its packages the installer works with Ubuntu's
Calamares, but can crash as described in decision 0004.

## Test

```sh
tools/container.sh tools/validate-build.sh --only installer
tests/system/installer/run.sh --help
```

The first command checks the settings against Calamares' schemas, tests the
modules in `modules/` and builds the package.

The second one installs in virtual machines, see
[`tests/system/installer`](../tests/system/installer). It drives the real pages
with mouse and keyboard, starts the installed disk alone and checks the result.
It only uses disk image files that it creates itself.

Results on 24 December 2026, with the packages from this folder and a small Ubuntu test
image. The processor was emulated, so there was no KVM:

| Test | Result |
| --- | --- |
| Whole disk, UEFI | Passed, also after a GRUB package update |
| Whole disk, BIOS | Passed |
| Whole disk, encrypted, German keyboard | Passed, the same keys open the disk at start |
| Beside another Linux system | Passed. Both systems start, and its data is unchanged |
| Installed disk with Secure Boot on | Passed, on fresh firmware without a boot entry |
| Cancel after the summary | Passed. The disk is byte-identical |

## Known limitations

- With encryption, characters that need AltGr cannot be typed at the passphrase
  prompt, and LUKS1 protects weak passphrases less well than LUKS2.
- Installing beside Ubuntu, or a system based on it, replaces its entry in the
  firmware's boot menu, and its next GRUB update can take the entry back.
- The clock is set to UTC, which Windows does not expect.
- The swap file has a fixed size of 512 MiB and does not allow hibernation.
- The slideshow is in English only.
- The virtual machine tests start Calamares directly. They do not cover the
  launcher, its permission rule or typing in a Plasma Wayland session.
- LVM and RAID are not offered or tested.
- An ext4 installation, or one with a separate `/boot`, cannot use system
  snapshots.
- No installation on real hardware has been tested.
