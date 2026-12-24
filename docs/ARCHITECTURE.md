# Architecture

## Purpose

NEXUS OS combines a stable Ubuntu LTS base with its own desktop experience. It
reuses proven components and replaces user-facing parts one at a time, so each
milestone gives a working system.

## Layers

```
 NEXUS applications        apps/           Qt 6/QML          working, not in an image yet
 NEXUS shell               desktop/        Qt 6/QML          working
 KDE Plasma, KWin          Ubuntu packages Wayland session   Phase 2
 NEXUS services            system/         Rust, D-Bus       working, not in an image yet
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
| Flatpak | 1.16.6 |
| Calamares | 3.3.14 |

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

## What exists now

- `Nexus.UI`, the shared QML design module
- the panel, dock, launcher, notifications and background, which share
  `Nexus.ShellKit`, and a login session that runs them in place of `plasmashell`
- `nexus-shell`, a window that shows the design module
- the system services, their two Debian packages, and `Nexus.System`, the QML
  module that shows them
- the `rootfs` build stage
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
  answer before any public image. See
  [decision 0001](decisions/0001-ubuntu-base.md).
- **Secure Boot.** Ubuntu's signed boot loader and kernel can be used
  unmodified. A NEXUS kernel or boot loader would need its own signing.
