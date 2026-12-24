# NEXUS OS

NEXUS OS is a Linux distribution in early development. It is based on Ubuntu
26.04 LTS and uses KDE Plasma, KWin and Wayland. The goal is a complete
desktop operating system with its own interface, installer and image.

**There is nothing to install or download yet.** The repository contains:

- a build for a live ISO with the NEXUS desktop, system services and installer
- a test that boots the ISO in a virtual machine with BIOS and UEFI
- the NEXUS desktop shell: panel, dock, launcher, notifications and background
  as Qt 6/QML programs on KWin, with a login session
- a Qt 6/QML design module with a liquid glass look
- scripts to check, build and test the project

The image starts the NEXUS desktop. Plasma can be chosen on the login screen.
The image has passed its boot test in virtual machines with BIOS, UEFI and Secure
Boot, but has not run on real hardware. See the [roadmap](docs/ROADMAP.md).

![The live desktop in a virtual machine](docs/images/live-desktop.png)

![The desktop in dark mode](docs/images/desktop-dark.png)

## Only want the design?

If you want the NEXUS look without installing a whole operating system, see the
[Nexus Windows Reskin](https://github.com/Davidgelmann/nexus-windows-reskin).
It is a separate project that brings the design to Windows.

## Quick start

You need Git and Docker or Podman. On Windows, use WSL 2.

```sh
git clone https://github.com/Davidgelmann/nexus-os.git
cd nexus-os
tools/container.sh tools/validate-build.sh
```

This builds an Ubuntu 26.04 development container, compiles the prototype and
runs the checks. To build the ISO and start it in a virtual machine, or to see
the prototype, follow [docs/BUILDING.md](docs/BUILDING.md). The ISO has separate
tests, described in [tests/README.md](tests/README.md).

## Documentation

| Document | Content |
| --- | --- |
| [Architecture](docs/ARCHITECTURE.md) | Layers, processes and trust boundaries |
| [Roadmap](docs/ROADMAP.md) | Eight phases with exit criteria |
| [Building](docs/BUILDING.md) | Setup, the ISO, virtual machines and troubleshooting |
| [Installation](docs/INSTALLATION.md) | The live session and the rules for testing |
| [Design system](docs/DESIGN_SYSTEM.md) | Colours, type, spacing and controls |
| [Decisions](docs/decisions) | Why the main technologies were chosen |
| [Contributing](CONTRIBUTING.md) | Workflow and code rules |
| [Security](SECURITY.md) | Reporting problems and security rules |

## Licence

GPL-3.0-or-later, see [LICENSE](LICENSE). NEXUS OS is not affiliated with or
endorsed by Canonical or KDE. Ubuntu is a trademark of Canonical Ltd.
