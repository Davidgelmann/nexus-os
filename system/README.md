# System layer

**Status:** the services work and have Debian packages. No image contains them
yet, and they have not been tested on real hardware.

**Purpose:** background services and system integration in Rust. Services wrap
existing interfaces instead of replacing them:

| Folder | Builds on | Status |
| --- | --- | --- |
| [`interfaces/`](interfaces/README.md) | The D-Bus contracts | Working |
| `nexus-core/` | Shared Rust types, logging and D-Bus helpers | Working |
| [`nexus-hardware/`](nexus-hardware/README.md) | `/sys`, `ubuntu-drivers`, PackageKit | Working |
| [`nexus-power/`](nexus-power/README.md) | UPower, power-profiles-daemon, logind | Working |
| [`nexus-network/`](nexus-network/README.md) | NetworkManager | Working |
| [`nexus-bluetooth/`](nexus-bluetooth/README.md) | BlueZ | Working |
| [`nexus-audio/`](nexus-audio/README.md) | PipeWire's PulseAudio interface | Working |
| [`nexus-update/`](nexus-update/README.md) | PackageKit, APT | Working |
| [`nexus-flatpak/`](nexus-flatpak/README.md) | libflatpak | Working |
| [`nexus-recovery/`](nexus-recovery/README.md) | Btrfs, GRUB, APT | Working, with the installer's disk layout only |
| `nexus-daemons/` | The program `nexus-services` and its systemd user unit | Working |
| `packaging/` | Debian control files and maintainer scripts | Working |
| `nexus-settings/` | KConfig, `localed`, `timedated` | Empty, Phase 3 and 4 |

**Not tested with real devices:** Wi-Fi radios, Bluetooth, batteries, backlight,
sound cards, downloads from Flathub, and the installation of a graphics driver.
[`docs/HARDWARE_TESTS.md`](../docs/HARDWARE_TESTS.md) is the list for a person
with a computer.

**Rules:** user services run as the user. An operation that needs more rights
goes through a small D-Bus service with a polkit action, never a root desktop
process.

**Build:** see [`docs/BUILDING.md`](../docs/BUILDING.md).

```sh
tools/container.sh tools/build-system.sh     # build and test
tools/container.sh system/build-package.sh   # build the packages
tests/system/service-packages.sh             # test the packages, on the host
```
