# Roadmap

A phase is finished when every exit criterion has been shown to work. Phases
are not skipped.

## Phase 1: Foundation (finished)

- [x] Ubuntu release chosen and documented
- [x] Repository, documentation and decisions
- [x] Build, validation and container scripts
- [x] Qt 6/QML prototype with theme, both colour modes and navigation
- [x] Unit tests, formatting, static analysis and CI
- [x] Root filesystem from a pinned snapshot as the start of the ISO pipeline
- [x] Root filesystem confirmed identical on two different machines

**Exit:** all checks pass locally and in CI, and the prototype shows its first
frame under KWin.

## Phase 2: Bootable image (finished)

Written:

- [x] NEXUS packages for branding and settings, own `os-release`
- [x] Logo, wallpaper, boot menu, boot splash and login themes
- [x] `iso/build.sh --stage image`: kernel, `casper`, boot loaders for UEFI and
  BIOS, Plasma
- [x] Automated boot test in QEMU, also in CI

Exit criteria:

- [x] The image boots with BIOS to a Plasma Wayland desktop
- [x] The image boots with UEFI to a Plasma Wayland desktop
- [x] Two builds of the image are identical

**Exit:** `tests/iso/boot-image.sh` passes with both kinds of firmware, and
`tests/iso/reproducible-image.sh` passes.
Both did on 24 December 2026, see [decision 0005](decisions/0005-live-boot.md#verification).

## Phase 3: NEXUS desktop

- Panel, dock, launcher and notifications on layer-shell
- Session management, themes and shared settings

All of these are built and tested in a nested KWin session without a GPU. Still
open: a test with a screen reader and blur on real graphics. The live image logs
in to this session, and the boot test checks that every part runs.

**Exit:** daily tasks work without `plasmashell`, with keyboard and screen reader.

## Phase 4: Applications

- [x] Files, Terminal, Settings, Control Center, Welcome, Store and Update
      Center, tested with mock services and in a nested KWin session
- [ ] The applications are part of an image and work with the real services
- [ ] A test with a screen reader

**Exit:** each application replaces its KDE counterpart for common tasks.

## Phase 5: Installer

- [x] Calamares with NEXUS branding, partitioning and encryption options
- [x] Compatibility with Ubuntu 26.04 checked, see
  [decision 0004](decisions/0004-installer.md)
- [x] Erase-disk install starts, UEFI and BIOS
- [x] Dual-boot install beside Linux starts both systems. Windows is untested
- [x] Encrypted install starts
- [ ] The same tests pass with the NEXUS live image instead of the test image

**Exit:** erase-disk, dual-boot and encrypted installs work in virtual
machines and boot afterwards. Physical tests start only after that.

## Phase 6: System integration

- [x] Services for drivers, network, audio, Bluetooth, power, updates, Flatpak
      and recovery, tested with real daemons or mock objects
- [x] Debian packages, tested in a container
- [x] A broken update is undone from the boot menu in a virtual machine
- [x] [Hardware test list](HARDWARE_TESTS.md) written
- [x] The services are part of the live image
- [ ] The hardware test list was worked through on a real computer

**Exit:** a failed update can be undone, and a hardware test list exists.

## Phase 7: Gaming

- [x] Sources of Steam and graphics drivers decided, see
      [decision 0008](decisions/0008-gaming.md)
- [x] [Instructions, a list of games and a test sheet](GAMING.md) written. The
      list has results of others, none from NEXUS OS
@@RM@@
- [ ] The [gaming steps](HARDWARE_TESTS.md#10-games) were worked through on
      computers with AMD, Intel and NVIDIA graphics
- [ ] Results of our own for the list of games

**Exit:** documented results for a list of games. Proton does not run every
Windows game: anti-cheat, drivers and hardware all matter.

## Phase 8: Release engineering

- Versioning, signed checksums, release notes, update channels

**Exit:** a tagged commit produces a tested, signed image without manual steps.
