# 0004: Calamares as the installer candidate

- **Status:** proposed, to be confirmed by tests in Phase 5
- **Date:** 23 December 2026

## Context

The project plan asks to evaluate Calamares and to check that it fits the base
before committing.

## Findings

- Ubuntu 26.04 has Calamares 3.3.14 in `universe`, with an update in
  `resolute-updates`.
- The archive also has `calamares-settings-ubuntu-common` and settings packages
  for Kubuntu and Lubuntu. These show working configurations on this base.
- Installer bugs were reported while 26.04 was in development. We have not
  checked whether these two are fixed:
  - An installer crash on Kubuntu. A developer traced it to
    `calamares-settings-ubuntu` and `livecd-rootfs` being out of step, not to
    Calamares itself. NEXUS does not use `livecd-rootfs`, so the packaged
    settings may not fit our image unchanged.
  - A failure when running `dracut` on Lubuntu.
- In May 2025, Ubuntu's Technical Board list discussed a request that all
  flavours move to Ubuntu's own installer. Flavour developers objected.
  Calamares may get less attention in Ubuntu later.

## Proposal

Use Calamares. It is made for independent distributions, has a branding system
and uses Qt. Start from Ubuntu's configuration for `casper` images, not from an
empty one.

Ubuntu's Flutter-based installer is the fallback. It is closely tied to
Canonical's image layout and is harder to rebrand.

## Before accepting

- [ ] Installs from a NEXUS live image in a virtual machine, UEFI and BIOS
- [ ] Encrypted install works with `initramfs-tools`, which the live image uses
  instead of `dracut`, see [0005](0005-live-boot.md)
- [ ] Dual-boot keeps the other system bootable
- [ ] Secure Boot works after installation

## Sources

- [calamares-settings-ubuntu on Launchpad](https://launchpad.net/ubuntu/+source/calamares-settings-ubuntu)
- [Kubuntu 26.04 installer crash, bug 2143930](https://lists.ubuntu.com/archives/foundations-bugs/2026-March/546633.html)
- [dracut failure, bug 2142456](https://lists.ubuntu.com/archives/lubuntu-devel/2026-February/002199.html)
- [Technical Board discussion, May 2025](https://lists.ubuntu.com/archives/technical-board/2025-May/003024.html)
