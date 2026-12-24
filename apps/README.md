# Applications

**Status:** all seven work and are tested with mock services. They are not part
of an image yet.

**Purpose:** NEXUS applications built with Qt 6/QML on the shared `Nexus.UI`
module.

| Folder | Application |
| --- | --- |
| [`nexus-files/`](nexus-files/README.md) | File manager |
| [`nexus-terminal/`](nexus-terminal/README.md) | Terminal with tabs |
| [`nexus-settings/`](nexus-settings/README.md) | Network, sound, displays, appearance and the other settings |
| [`nexus-control-center/`](nexus-control-center/README.md) | State of the computer: performance, processes, storage, recovery |
| [`nexus-store/`](nexus-store/README.md) | Software from Ubuntu and Flathub |
| [`nexus-update-center/`](nexus-update-center/README.md) | Updates of the system and of applications |
| [`nexus-welcome/`](nexus-welcome/README.md) | First-run introduction |
| [`nexus-appkit/`](nexus-appkit/README.md) | What the applications share |

## Architecture

Each application is a program `nexus-NAME` with a QML module `Nexus.Name`. Its
desktop file is `io.github.davidgelmann.NexusName.desktop`. The logic is in C++
classes that work without a window. The system services are reached through
`Nexus.System`. No application runs as root: the services ask polkit.

## Build and test

```sh
tools/build-desktop.sh                                    # everything
cmake --preset dev -DNEXUS_APPS="files;terminal"          # only some of them
ctest --preset dev -R tst_file                            # tests of one
tools/container.sh tests/integration/session.sh tests/integration/apps.sh
```

The last command starts every application in a real KWin session with glass and
leaves pictures in `build/session/apps`.
