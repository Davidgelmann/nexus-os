# ISO layer

## Purpose

Builds NEXUS OS images from a fixed point in time of the Ubuntu archive.

## Stages

| Stage | Result in `iso/output` | Needs free |
| --- | --- | --- |
| `rootfs` (default) | `nexus-os-VERSION-amd64-rootfs.tar`: base root filesystem without a kernel | 2 GiB |
| `image` | `nexus-os-VERSION-amd64.iso`: live desktop | 16 GiB |

Each result comes with a package list (`.manifest`) and checksums (`.sha256`).
The reasoning is in [decision 0003](../docs/decisions/0003-iso-build.md) for the
root filesystem and [decision 0005](../docs/decisions/0005-live-boot.md) for the
live image.

## Architecture

| Path | Content |
| --- | --- |
| `build.sh` | Runs one build stage |
| `config/release.conf` | Ubuntu release, CPU architecture and archive snapshot |
| `config/packages-*.txt` | Packages: `base` for both stages, `live` for every ISO, `desktop` for the full ISO |
| `config/grub.cfg` | Boot menu, the same for BIOS and UEFI |
| `hooks/live-system.sh` | Turns the installed packages into the live system and collects the boot files |
| `hooks/package-cache.sh` | Loads and saves downloaded packages for `--cache` |
| `includes/` | Files copied into the live system: APT sources, `casper` settings, netplan |
| `scripts/assemble-iso.sh` | Packs the root filesystem and boot files into the ISO |

The `image` stage builds the NEXUS packages with
[`distribution/build-packages.sh`](../distribution/README.md),
`system/build-package.sh` and `installer/build-package.sh`, installs them with
`mmdebstrap` from a temporary repository, and then runs the hook and
`assemble-iso.sh`.

## Dependencies

[`tools/packages/iso.txt`](../tools/packages/iso.txt), root rights in a
container, and access to `https://snapshot.ubuntu.com` and
`http://archive.ubuntu.com`. The desktop image also
needs [`tools/packages/desktop.txt`](../tools/packages/desktop.txt), because it
compiles `nexus-shell`.

## Build and test

```sh
tools/build-iso.sh --stage image --check
tools/build-iso.sh --stage image
tests/iso/boot-image.sh --iso iso/output/nexus-os-0.1.0-dev-amd64.iso --firmware uefi
```

| Option | Effect |
| --- | --- |
| `--stage NAME` | `rootfs` or `image` |
| `--minimal` | `image` only: no desktop and no NEXUS packages, for quick tests of the boot process. The result ends in `-minimal.iso` and does not pass the boot test, which expects a desktop |
| `--cache DIR` | `image` only: keeps downloaded packages and uses them again |
| `--extra DIR` | `image` only: adds packages, for the Calamares with the NEXUS patch, see [installer](../installer/README.md#build). Without it the image has Ubuntu's Calamares, which can crash |
| `--output DIR` | Another place for the results |
| `--check`, `--dry-run` | Checks the requirements, or also prints the commands |

Paths must be inside the repository when the build runs in the container. Git
ignores `iso/output`. [tests/README.md](../tests/README.md) describes the boot
test and the two reproducibility tests.

## What is in the ISO

| Path | Content |
| --- | --- |
| `casper/vmlinuz`, `casper/initrd` | Ubuntu's signed kernel, and the initramfs with `casper` |
| `casper/filesystem.squashfs` | Root filesystem, compressed with zstd |
| `casper/filesystem.manifest` | Package list |
| `EFI/BOOT/` | Ubuntu's signed `shim`, MokManager and GRUB. An EFI partition holds a second copy |
| `boot/grub/` | Boot menu, font, theme, and the GRUB modules for BIOS |
| `.disk/info`, `md5sum.txt` | Marks the medium for GRUB, checksums for `casper-md5check` |

The ISO is a hybrid with four ways to start:

| | As a CD | As a USB stick or disk |
| --- | --- | --- |
| BIOS | El Torito, `eltorito.img` | GRUB in the first sector |
| UEFI | El Torito, points to the EFI partition | EFI partition in the GPT |

The boot test covers both columns.

## Live session

The boot menu has the live session, the same with safe graphics (`nomodeset`),
and a check of the medium. With UEFI it also opens the firmware settings.

- `casper` creates the user `nexus` with an empty password and `sudo` without a
  password, names the computer `nexus-live` and logs in on Wayland.
- `casper-bottom/70nexus_live` turns off the automatic screen lock and picks the
  NEXUS session for the login. Plasma can still be chosen on the login screen.
- "Install NEXUS OS" is the first application in the dock of the live session.
- Automatic updates are off, because they would only fill the memory.
- `uuid=` in the boot menu names the medium, so `casper` never starts the system of
  another live medium in the same computer.
- Linux swap partitions of the computer stay unused. An empty `13swap` script
  replaces the one from `casper`.
- Changes are kept in memory and lost at shutdown. `nopersistent` stops
  `casper` from creating a partition on a USB stick.
- `fsck.mode=skip` leaves out the check of the whole medium at each start. The
  third menu entry does it.
- APT uses the normal Ubuntu archive, not the snapshot.

## Known limitations

- There is no initramfs in the root filesystem. The installer creates one.
- With Secure Boot, GRUB refuses the theme's fonts and uses its built-in one.
- `includes/` still has two files that installed systems would need too, the
  APT sources and the netplan file. They belong in a package before Phase 5.
- The root filesystem of the `rootfs` stage has no kernel and cannot boot.
- Files in `iso/output` belong to root, because the container runs as root.
- Do not publish an image. Ubuntu's terms for redistribution are an
  [open question](../docs/decisions/0001-ubuntu-base.md).
