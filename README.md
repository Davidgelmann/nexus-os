# NEXUS OS

NEXUS OS is a Linux distribution in early development. It is based on Ubuntu
26.04 LTS and will use KDE Plasma, KWin and Wayland. The goal is a complete
desktop operating system with its own interface, installer and image.

**There is nothing to install yet.** The repository contains:

- the NEXUS desktop shell: panel, dock, launcher, notifications and background
  as Qt 6/QML programs on KWin, with a login session
- a Qt 6/QML design module with a liquid glass look
- scripts to check, build and test the project
- a build for an Ubuntu base root filesystem, which cannot boot yet

A bootable image is the goal of Phase 2. See the [roadmap](docs/ROADMAP.md).

![The desktop in dark mode](docs/images/desktop-dark.png)

## Quick start

You need Git and Docker or Podman. On Windows, use WSL 2.

```sh
git clone https://github.com/Davidgelmann/nexus-os.git
cd nexus-os
tools/container.sh tools/validate-build.sh
```

This builds an Ubuntu 26.04 development container, compiles the prototype and
runs the checks. The root filesystem has a separate test, described in
[tests/README.md](tests/README.md). To see the prototype itself, follow
[docs/BUILDING.md](docs/BUILDING.md).

## Documentation

| Document | Content |
| --- | --- |
| [Architecture](docs/ARCHITECTURE.md) | Layers, processes and trust boundaries |
| [Roadmap](docs/ROADMAP.md) | Eight phases with exit criteria |
| [Building](docs/BUILDING.md) | Setup, scripts and troubleshooting |
| [Installation](docs/INSTALLATION.md) | Current status and the rules for testing |
| [Design system](docs/DESIGN_SYSTEM.md) | Colours, type, spacing and controls |
| [Decisions](docs/decisions) | Why the main technologies were chosen |
| [Contributing](CONTRIBUTING.md) | Workflow and code rules |
| [Security](SECURITY.md) | Reporting problems and security rules |

## Licence

GPL-3.0-or-later, see [LICENSE](LICENSE). NEXUS OS is not affiliated with or
endorsed by Canonical or KDE. Ubuntu is a trademark of Canonical Ltd.
