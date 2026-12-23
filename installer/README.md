# Installer

**Status:** empty, planned for Phase 5. The evaluation so far is in
[decision 0004](../docs/decisions/0004-installer.md).

**Purpose:** puts NEXUS OS on a disk, with NEXUS branding.

| Folder | Planned content |
| --- | --- |
| `calamares/` | `settings.conf` and module order |
| `branding/` | NEXUS slideshow and style |
| `modules/` | Custom modules, only where the packaged ones fall short |
| `configuration/` | Per-module configuration |

**Rule:** the installer never writes to a disk before the person has reviewed
a summary and confirmed it. Tests use virtual disks only.
