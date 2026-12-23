# 0001: Ubuntu 26.04 LTS as the base

- **Status:** accepted
- **Date:** 23 December 2026

## Context

NEXUS OS needs one supported Ubuntu LTS release. Two were realistic. The
versions below come from the package indexes of `archive.ubuntu.com` on the
date above, including updates.

| | 24.04 LTS | 26.04 LTS |
| --- | --- | --- |
| Point release | 24.04.5 | 26.04.1 |
| Plasma and KWin | 5.27, based on Qt 5 | 6.6.7, based on Qt 6 |
| Qt 6 | 6.4.2 | 6.10.2 |
| LayerShellQt | 5.27, for Qt 5 | 6.6.4, for Qt 6 |
| Kernel | 6.8, or 7.0 through HWE | 7.0 |
| Mesa | 25.2.8 | 26.2.4 |
| Calamares | 3.3.5 | 3.3.14 |

## Decision

Use Ubuntu 26.04 LTS "Resolute Raccoon", `amd64`.

The project requires Qt 6 with KDE Plasma. On 24.04 that would mean mixing a
Qt 5 desktop with Qt 6 programs, or maintaining our own Plasma packages.
26.04 provides both from one archive, with newer graphics drivers for games.

The plain `amd64` architecture is used, not Ubuntu's `amd64v3` variant, so
older 64-bit computers stay supported.

## Consequences

- The build container and CI use 26.04. Hosts with another version use
  `tools/container.sh`.
- **Support differs by component.** Ubuntu's announcement gives the main
  release five years and flavours such as Kubuntu three. Plasma and Qt 6 are in
  `universe`. NEXUS OS should not promise more than three years, until about
  April 2029, unless it takes over that maintenance.
- 26.04 uses `dracut` by default instead of `initramfs-tools`. Phase 2 must
  check that live boot works with it.

## Open question: Canonical's policy

Canonical's intellectual property policy says that anyone who redistributes a
modified version outside its approval must "remove and replace the Trademarks
and will need to recompile the source code to create your own binaries". It
also says the policy does not affect rights under the open source licences.

How this applies to a distribution that installs unmodified packages from
Ubuntu's archive is a legal question that this project cannot settle alone.
Development and private testing can continue. **Before the first public image,
ask Canonical or a lawyer.** The NEXUS name also needs a trademark search.

## Sources

- [Ubuntu 26.04 LTS release announcement](https://lists.ubuntu.com/archives/ubuntu-announce/2026-April/000323.html)
- [Ubuntu 26.04 LTS release notes](https://documentation.ubuntu.com/release-notes/26.04/)
- [Canonical intellectual property policy](https://canonical.com/legal/intellectual-property-policy)
