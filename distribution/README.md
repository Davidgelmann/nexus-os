# Distribution layer

**Status:** empty, starts in Phase 2.

**Purpose:** everything that turns an Ubuntu base into NEXUS OS as Debian
packages.

| Folder | Planned content |
| --- | --- |
| `packages/` | Debian packaging for NEXUS components and metapackages |
| `apt/` | APT preferences and update policy |
| `flatpak/` | Flathub remote definition |
| `repositories/` | NEXUS repository layout and signing process, without keys |
| `defaults/` | Default Plasma, KWin and application settings |
| `system-config/` | os-release, systemd presets and similar files |

**Rule:** settings reach the image through packages, not loose files, so that
installed systems receive later changes through APT.
