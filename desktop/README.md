# Desktop layer

## Purpose

The NEXUS user interface: a shared design module and, step by step, the shell
components that will replace parts of KDE Plasma.

## Architecture

| Folder | Content | Status |
| --- | --- | --- |
| `nexus-ui/` | QML module `Nexus.UI`: theme, palettes, controls. Depends on Qt only | Working |
| `nexus-shell/` | Prototype window with navigation, appearance settings and system facts | Working prototype |
| `nexus-system/` | QML module `Nexus.System`: the system services as QML types | Working, used by the panel |
| `nexus-shellkit/` | QML module `Nexus.ShellKit`: settings, application launching, blur, popups and messages between components | Working |
| `nexus-panel/`, `nexus-dock/`, `nexus-launcher/`, `nexus-notifications/`, `nexus-background/` | The shell. Five programs on the layer-shell protocol | Working |
| `nexus-session/` | Login session "NEXUS", KWin defaults and colours for Plasma applications | Working |
| `nexus-widgets/` | Desktop widgets | Empty |

`nexus-shell` has three build targets. `nexus-shell-core` is plain C++ that
parses system files. `nexus-shell-module` is the QML module `Nexus.Shell`.
`nexus-shell` is the program. Tests load the same module as the program.

## Dependencies

Qt 6.10 or later: Core, Gui, Qml, Quick, Quick Layouts and Quick Templates. The
tests also need Qt Test and Qt Quick Test.
Package names are in [`tools/packages/desktop.txt`](../tools/packages/desktop.txt).

## Build and test

```sh
tools/container.sh tools/build-desktop.sh
```

On Ubuntu 26.04, run `tools/build-desktop.sh` directly, then start
`build/dev/desktop/nexus-shell/nexus-shell`.

## Known limitations

- `nexus-shell` is a normal window for the design system. The desktop shell is
  the other programs.
- Color mode affects NEXUS programs only, not Plasma or other applications.
- The interface is in English. Texts are marked for translation, but no
  translations exist.
- Screen reader roles are set in QML but have not been tested with Orca.
- Rendering has been tested in software only, not on a real GPU.
