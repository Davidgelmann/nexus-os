# Architecture

## Purpose

NEXUS OS combines a stable Ubuntu LTS base with its own desktop experience. It
reuses proven components and replaces user-facing parts one at a time, so each
milestone gives a working system.

## Layers

```
 NEXUS applications        apps/           Qt 6/QML          working, in the live image
 NEXUS shell               desktop/        Qt 6/QML          the live image starts it
 KDE Plasma, KWin          Ubuntu packages Wayland session   in the live image
 NEXUS services            system/         Rust, D-Bus       working, in the live image
 systemd, NetworkManager, PipeWire, UPower, PackageKit       Ubuntu packages
 Ubuntu 26.04 LTS          APT, Linux 7.0, Mesa              pinned snapshot
```

`distribution/` packages the NEXUS parts, `iso/` assembles images and
`installer/` puts them on a disk.

## Component versions

Read from the Ubuntu archive on 23 December 2026:

| Component | Version in 26.04 |
| --- | --- |
| Linux (`linux-generic`) | 7.0.0-56 |
| systemd | 259.9 |
| APT | 3.2.2 |
| Plasma and KWin | 6.6.7 |
| Qt | 6.10.2 |
| Mesa | 26.2.4 |
| NVIDIA driver, not in the image | 580.196, 595.112, 620.73 |
| Flatpak | 1.16.6 |
| Calamares | 3.3.14 |
| `casper` | 26.04.2 |
| `shim` | 15.8 |
| GRUB | 2.14 |

## Live image

```
 Firmware, BIOS or UEFI
   GRUB                     UEFI: started by shim, both signed and unmodified
     Kernel and initramfs   casper finds the medium and mounts the squashfs file,
                            with a writable layer in memory
       systemd, SDDM        logs in the live user nexus
         KWin, NEXUS shell  Wayland session, Plasma's services without plasmashell
```

NEXUS parts enter the image as eight Debian packages, so that installed systems
can get later changes through APT. [distribution/README.md](../distribution/README.md),
[system](../system/README.md) and [installer](../installer/README.md) describe them,
[iso/README.md](../iso/README.md) the image, and
[decision 0005](decisions/0005-live-boot.md) the choices behind it.

## Replacing Plasma step by step

1. **Phase 2:** an unmodified Plasma session with NEXUS branding and defaults.
   This gives a complete desktop from the start.
2. **Phase 3:** NEXUS panel, dock and launcher run as separate processes and
   replace `plasmashell` surfaces. They place themselves with the layer-shell
   protocol through KDE's LayerShellQt. KWin stays the compositor.
3. **Later:** Plasma parts are removed only when the NEXUS replacement covers
   their function, including accessibility.

Separate processes mean that a crash in the dock does not take down the panel.
systemd user units restart them. See
[decision 0007](decisions/0007-shell-components.md).

## Processes and rights

The services, the shell and the applications exist. The panel and the
applications use the services. The prototype window does not.

| Part | Runs as | Talks to |
| --- | --- | --- |
| KWin | User | Kernel DRM and input through logind |
| NEXUS shell and applications | User | KWin over Wayland, services over D-Bus |
| NEXUS user services | User | System services over D-Bus |
| NEXUS system helpers | Root or a dedicated user, started on demand | Checked by polkit for each action |

No graphical program runs as root. The installer is the one exception: Calamares
runs as root as a whole, only in the live session.

The user services are one program, `nexus-services`, which D-Bus starts on first
use. It asks NetworkManager, BlueZ, UPower, logind, PackageKit, Flatpak and the
sound server to do the work, and polkit decides there. The only NEXUS program
that runs as root is `nexus-recoveryd`, for system snapshots
([decision 0006](decisions/0006-recovery.md)). The D-Bus contracts are in
[`system/interfaces`](../system/interfaces/README.md).

## Games

```
 Steam, from Ubuntu's archive    installed by the person, updates itself
   nexus-game                    launch option: GameMode, MangoHud, choice of graphics
     Proton or a Linux game      Steam's containers
       Vulkan, 64-bit and 32-bit Mesa in the image, NVIDIA through ubuntu-drivers
         Kernel                  Ubuntu's own, with ntsync loaded
```

`Nexus1.Gaming`, one more interface of `nexus-services`, checks these layers and
installs what is missing through PackageKit. It takes no package names from its
caller. `nexus-game` is a plain command without rights of its own: a missing tool
never stops the game. The image has the `i386` architecture enabled but no
`i386` package. See [decision 0008](decisions/0008-gaming.md).

## What exists now

- `Nexus.UI`, the shared QML design module
- the panel, dock, launcher, notifications and background, which share
  `Nexus.ShellKit`, and a login session that runs them in place of `plasmashell`
- `nexus-shell`, a window that shows the design module
- the NEXUS packages for branding, desktop defaults and the shell
- a live ISO that starts the NEXUS session, with the services and the installer
- a test that boots the ISO in QEMU with BIOS and UEFI
- the system services, their two Debian packages, and `Nexus.System`, the QML
  module that shows them
- the checks and tools for games, not yet tried on real graphics
- the development container, scripts, checks, tests and CI

Everything else in this document is a plan.

## Settings

NEXUS settings are two files in `~/.config/nexus-os`. `nexus-shell.conf` holds
the appearance and `desktop.conf` holds the dock, background and notifications.
Every component watches both, so a change shows everywhere at once. Plasma
applications get the colour mode through a NEXUS colour scheme.

## Open risks

- **Universe support period.** Plasma and Qt 6 are in Ubuntu's `universe`
  component. Canonical supports the main release for five years, while flavours
  such as Kubuntu get three. See [decision 0001](decisions/0001-ubuntu-base.md).
- **Ubuntu trademarks and binaries.** Canonical's policy asks modified
  versions to replace the trademarks and recompile the source. This needs an
  answer before any public image. Until then CI does not upload the images that
  it builds. See [decision 0001](decisions/0001-ubuntu-base.md).
- **Secure Boot.** Ubuntu's signed boot loader and kernel can be used
  unmodified, and the live image does. A NEXUS kernel or boot loader would need
  its own signing. The boot menu, initramfs and root filesystem are not signed.
