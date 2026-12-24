# 0003: Image builds with mmdebstrap and archive snapshots

- **Status:** accepted. [0005](0005-live-boot.md) adds the details of the live image
- **Date:** 23 December 2026

## Context

The same commit should give the same image, on any machine, also months later.
The normal Ubuntu archive changes daily, so it cannot provide that.

## Decision

1. **Input:** packages come from `snapshot.ubuntu.com` at the time set in
   `iso/config/release.conf`. Taking in updates is a visible commit. The package
   files themselves come from the normal archive while it has them, because the
   snapshot server is often slow. APT compares each with the snapshot's signed
   lists, so the result is the same.
2. **Root filesystem:** `mmdebstrap` creates it. File times are limited by
   `SOURCE_DATE_EPOCH`, which is set to the snapshot time.
3. **Image (Phase 2):** `mksquashfs` compresses the root filesystem,
   `casper` provides live boot, and `xorriso` writes a hybrid image with
   Ubuntu's signed `shim` and GRUB for UEFI, and GRUB for BIOS.
4. **Environment:** builds run in the project container, which needs the
   `SYS_ADMIN` capability to mount `/proc` in the new root filesystem.
5. **No host state:** the build clears the caller's environment except for
   proxies and `TMPDIR`, fixes umask, locale and time zone, and removes the
   `/etc/hostname` and `/etc/resolv.conf` that `mmdebstrap` copies from the
   build host. Both stay absent, and `/etc/machine-id` stays empty.
6. **Proof:** a test builds twice, with different host settings, compares the
   results byte by byte and searches them for values from the hosts.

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
- Phase 2 has to set the host name and `/etc/resolv.conf` in the live session
  and the installed system.
- An identical image also needs a fixed container image. Phase 8 should pin it.

## Verification

The first version of `tests/iso/reproducible-rootfs.sh` passed on 23 December
2026, but it built twice on the same host. Comparing its checksum with the one
from CI showed that two machines produced different archives from the same
packages. The builder's `/etc/hostname` and `/etc/resolv.conf` were in the
image.

The test now simulates two hosts. On 23 December 2026 it failed with the old
build script, where only those two files differed, and passed with the
corrected one. A separate build with an earlier snapshot time showed no trace
of the build machine's clock in file times or `/etc/shadow`.

After the fix, the cloud build machine and a GitHub runner produced the same
archive from commit `4984c1b`, with SHA-256 `f991c05f...30fff772`
([CI run](https://github.com/Davidgelmann/nexus-os/actions/runs/51452725289)).
Both used the same container definition within an hour of each other.
