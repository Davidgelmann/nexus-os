# 0003: Image builds with mmdebstrap and archive snapshots

- **Status:** accepted for the root filesystem, planned for the image
- **Date:** 23 December 2026

## Context

The same commit should give the same image, on any machine, also months later.
The normal Ubuntu archive changes daily, so it cannot provide that.

## Decision

1. **Input:** packages come from `snapshot.ubuntu.com` at the time set in
   `iso/config/release.conf`. Taking in updates is a visible commit.
2. **Root filesystem:** `mmdebstrap` creates it. File times are limited by
   `SOURCE_DATE_EPOCH`, which is set to the snapshot time.
3. **Image (Phase 2):** `mksquashfs` compresses the root filesystem,
   `casper` provides live boot, and `xorriso` writes a hybrid image with
   Ubuntu's signed `shim` and GRUB for UEFI, and GRUB for BIOS.
4. **Environment:** builds run in the project container, which needs the
   `SYS_ADMIN` capability to mount `/proc` in the new root filesystem.
5. **Proof:** a test builds twice and compares the results byte by byte.

## Alternatives

| Option | Why not |
| --- | --- |
| `live-build` | Ubuntu 26.04 ships 3.0~a57 with Ubuntu changes, a very old version of Debian's tool |
| `livecd-rootfs` | Built for Canonical's own build service and its flavours |
| Changing an existing Kubuntu ISO | Quick, but not independently buildable, and leftovers are hard to track |

## Consequences

- We maintain the image assembly ourselves. It is a few well-known tools.
- An installed system must use the normal Ubuntu archive, not the snapshot.
  Phase 2 has to write those APT sources.
- Snapshots have no security fixes made after their date. Move the snapshot
  forward before each release.
- An identical image also needs a fixed container image. Phase 8 should pin it.

## Verification

`tests/iso/reproducible-rootfs.sh` passed on 23 December 2026. Both builds of
the base root filesystem were identical.
