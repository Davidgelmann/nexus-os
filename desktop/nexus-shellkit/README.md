# Nexus.ShellKit

## Purpose

What every shell component shares: the program start, settings, application
launching, glass surfaces, popups and messages between components.

## Architecture

| Part | Task |
| --- | --- |
| `runShellComponent` | `main` of every component. Loads `Main.qml` and allows one copy |
| `ComponentService`, `RemoteComponent` | Open and close another component over D-Bus and read its status |
| `ShellSettings`, `ThemeSync` | Settings files, checked and watched, and their use in the theme |
| `AppLauncher` | Starts applications with KIO, so they get their own systemd scope |
| `ShellSurface`, `SurfaceRegion` | Glass for windows, its blur in KWin, and which part takes clicks |
| `OverlayWindow` | Full screen window for a popup. Escape or a click beside it closes it |
| `NexusIcon`, `NexusMark` | Icons of the desktop's theme, and the NEXUS mark |

`nexus_add_shell_component()` in `CMakeLists.txt` adds a component: a library
with its QML module, the program and the desktop file that KWin checks.

## Dependencies

`Nexus.UI`, Qt 6.10, LayerShellQt and KDE Frameworks (KIO, Service,
WindowSystem). See [`tools/packages/desktop.txt`](../../tools/packages/desktop.txt).

## Build and test

```sh
tools/container.sh tools/build-desktop.sh
tools/container.sh tests/integration/session.sh tests/integration/smoke.sh
```

## Known limitations

- Whether KWin blurs is read once, at the start of a component.
- The blur behind glass has not been tested on real graphics hardware.
