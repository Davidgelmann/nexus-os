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
- `casper` would turn on Linux swap partitions of the computer. An empty script of
  the same name in the image prevents that, so trying NEXUS OS writes to no disk.
- `casper` would accept any live medium that it finds first. The boot menu passes a
  UUID that is made from the squashfs file and stored on the medium.
- `nexus-shell` is compiled with the Qt of the development container, which
  comes from the current archive, not the snapshot. The image build stops with
  an unmet dependency when the two drift apart. Then move the snapshot forward.
- People cannot try NEXUS OS without building it until the question of
  redistribution is answered.

## Verification

`tests/iso/boot-image.sh` passed on 24 December 2026 with KVM on a GitHub runner,
about 70 seconds each ([CI run](https://github.com/Davidgelmann/nexus-os/actions/runs/51516744873)):

- as a CD with BIOS and with UEFI
- as a USB stick with BIOS, and with UEFI and Secure Boot enforced

`tests/iso/reproducible-image.sh` passed on the same day on one machine: both
builds of commit `791673a`, and a third one later, have the SHA-256
`ebc6eade...f2728d215`. Before that, comparing builds had found the build host's
DNS settings in a backup file of `systemd-resolved` and a software catalogue
cache that depends on the time. The build now removes both. Later commits were
not compared, and neither were two different machines.

Real hardware has not been tested.

## Sources

- [systemd credentials](https://www.freedesktop.org/software/systemd/man/latest/systemd.system-credentials.html)
- [SMBIOS type 11 strings](https://www.freedesktop.org/software/systemd/man/latest/smbios-type-11.html)
- [Ubuntu archive snapshot](https://snapshot.ubuntu.com/ubuntu/20261223T000000Z)
