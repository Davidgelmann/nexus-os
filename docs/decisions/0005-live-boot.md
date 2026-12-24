# 0005: Live boot with casper and signed boot loaders

- **Status:** accepted
- **Date:** 24 December 2026

## Context

[Decision 0003](0003-iso-build.md) chose `casper`, `mksquashfs` and `xorriso` for
the image, and [decision 0001](0001-ubuntu-base.md) left open whether live boot
works with `dracut`. Package facts below come from the archive snapshot
`20261223T000000Z`, which the image is built from.

- `casper` 26.04.2 depends on `initramfs-tools`. It consists of scripts for that
  tool and has no `dracut` module.
- `dracut` conflicts with `initramfs-tools`, so one system cannot have both.
- Ubuntu's kernel package recommends `dracut | linux-initramfs-tool`.
  `initramfs-tools` provides the second name, so it is a supported choice.

## Decision

1. **`casper` with `initramfs-tools`.** The image names `initramfs-tools`
   explicitly, so that APT does not choose `dracut`.
2. **Ubuntu's signed boot files for UEFI, unmodified.** `shim` starts
   `gcdx64.efi`, the signed GRUB for removable media. It searches for
   `/.disk/info` and then reads `/boot/grub/grub.cfg` from that medium. The
   normal signed GRUB, `grubx64.efi`, looks in `/EFI/ubuntu` instead. For BIOS,
   the build makes a GRUB image from the pinned `grub-pc-bin` package.
3. **No initramfs inside the squashfs file.** It is on the ISO next to the
   kernel. A second copy would be large and would only fit the live session.
4. **GNOME Web as the browser.** `firefox` and `chromium-browser` are packages
   that depend on `snapd`, and the image has no Snap. GNOME Web uses WebKitGTK,
   which has updates in `resolute-security`. The engine of Falkon, Qt WebEngine,
   has none there and none in `resolute-updates`.
5. **Tests enter through systemd credentials.** The boot test gives its collector
   to the guest in the SMBIOS tables of the virtual machine. systemd reads
   `systemd.extra-unit.*` and `systemd.unit-dropin.*` credentials from there. The
   tested image is therefore the real one, without test code or a special boot
   entry.
6. **Images are never uploaded.** CI builds and boots them, and keeps only logs,
   reports and screenshots. Anyone can download the artifacts of a public
   repository, and whether we may pass on such an image is an open question in
   [decision 0001](0001-ubuntu-base.md).

## Alternatives

| Option | Why not |
| --- | --- |
| Live support of `dracut` | Closer to Ubuntu's default, but we would replace what `casper` does for the user, login and host name, and Ubuntu's Calamares settings are made for `casper` images |
| Own GRUB image for UEFI | It would not start with Secure Boot, because it lacks a trusted signature |
| Firefox from Mozilla's APT repository or Flathub | Possible later. It adds a source of software outside Ubuntu, which is a decision of its own |
| Test service inside the image, or a separate test image | It would test something other than what people start, and could be left in by mistake |

## Consequences

- An installed system starts with `initramfs-tools`, not Ubuntu's default. The
  installer has to create the initramfs, and Phase 5 decides whether to stay with
  it. Encrypted installs need a test with it.
- The installer should leave out `casper` and the files that `iso/includes` adds
  for it.
- With Secure Boot, GRUB accepts no modules or fonts from the medium. The boot
  menu works with what is built into Ubuntu's GRUB and shows its built-in font.
- The boot menu, initramfs and squashfs file are not signed.
- `casper` turns on Linux swap partitions that it finds on `sd`, `hd` and `vd`
  disks. The live session is therefore not free of writes to such disks.
- People cannot try NEXUS OS without building it until the question of
  redistribution is answered.

## Verification

- BIOS boot, `tests/iso/boot-image.sh --firmware bios`: TODO-LEAD
- UEFI boot, `tests/iso/boot-image.sh --firmware uefi`: TODO-LEAD
- Secure Boot, the same with `--secure-boot`: TODO-LEAD
- Two identical builds, `tests/iso/reproducible-image.sh`: TODO-LEAD

Starting from a USB stick and on real hardware has not been tested.

## Sources

- [systemd credentials](https://www.freedesktop.org/software/systemd/man/latest/systemd.system-credentials.html)
- [SMBIOS type 11 strings](https://www.freedesktop.org/software/systemd/man/latest/smbios-type-11.html)
- [Ubuntu archive snapshot](https://snapshot.ubuntu.com/ubuntu/20261223T000000Z)
