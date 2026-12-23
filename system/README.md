# System layer

**Status:** empty. Phase 1 contains no Rust code, because nothing needs a
service yet.

**Purpose:** background services and system integration. Rust is the default
language here. Services wrap existing interfaces instead of replacing them:

| Folder | Builds on | Phase |
| --- | --- | --- |
| `nexus-core/` | Shared Rust types, logging and D-Bus helpers | 3 |
| `nexus-settings/` | KConfig, `localed`, `timedated` | 3 and 4 |
| `nexus-update/` | PackageKit or APT, Flatpak, polkit | 4 and 6 |
| `nexus-hardware/` | udev, UPower, `ubuntu-drivers` | 6 |
| `nexus-network/` | NetworkManager over D-Bus | 6 |
| `nexus-daemons/` | systemd units for the services above | 3 onwards |

**Rules:** user services run as the user. An operation that needs more rights
goes through a small D-Bus service with a polkit action, never a root desktop
process.
