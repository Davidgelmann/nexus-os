# NEXUS Welcome

## Purpose

The first window a new user sees. Six steps: greeting, look, network,
applications, tips and where to go next. On a live medium the first step also
offers the installer.

## Architecture

| Part | Content |
| --- | --- |
| `src/appearancefile` | Writes `nexus-os/nexus-shell.conf`. `ShellSettings` reads it in every NEXUS program |
| `src/firstrun` | Decides whether to open at login, stored in `nexus-os/NexusWelcome.conf` |
| `src/livesession` | Detects a live medium by `/run/casper` or `boot=casper` |
| `src/setup` | QML singleton `Setup` in front of these three |
| `qml/Main.qml` | Steps, navigation and the pane of glass that flows from step to step |
| `qml/StepPage.qml` | Base of the steps. Its `pane` tells the window which shape the glass takes |

The network and Flathub steps use `NexusService`. Without the services they say
so and offer nothing. Flathub is only turned on after a press of the button.
Links to programs that are not installed are hidden.

### Opening at login

`/etc/xdg/autostart/io.github.davidgelmann.NexusWelcome.desktop` runs
`nexus-welcome --first-run`. With this option the program ends at once, before
it loads any interface, unless it should open:

| `showAtLogin` | `finished` | Opens |
| --- | --- | --- |
| not set | not set | yes |
| not set | `true` | no |
| `true` / `false` | any | yes / no |

`finished` is set when the last step is reached, also with Skip, and when the
window is closed on any step, so it opens by itself only once. `showAtLogin`
is the switch on that step. Without the option the program always opens.
`--page NAME` opens a step: `greeting`, `look`, `connect`, `applications`,
`tips` or `done`.

## Dependencies

`Nexus.UI`, `Nexus.ShellKit`, `Nexus.AppKit`, `Nexus.System` and KService.
`nexus-settings` and the installer (`nexus-installer.desktop`, planned for
Phase 5) are optional.

## Build and test

```sh
cmake --build --preset dev --target nexus-welcome
ctest --preset dev -R tst_welcome
```

Packages must configure with `-DCMAKE_INSTALL_SYSCONFDIR=/etc`, or the autostart
entry lands below the prefix, where no desktop looks for it.

## Known limitations

- `--help` does not list `--first-run`, because the shared parser does not know it.
- Applications are found through the desktop's menu, so links stay hidden
  without an `applications.menu`.
- Without glass (Reduce transparency or no shaders) the drops beside the name are
  left out. The pictures of the unit tests are made without glass.
- No desktop shortcuts are listed, because the shell does not define any yet.
