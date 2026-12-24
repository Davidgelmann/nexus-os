# NEXUS Settings

## Purpose

The settings of the desktop and the computer in one window.

```sh
nexus-settings                 # the first page
nexus-settings --page power    # a page by its name
```

The pages are `network`, `bluetooth`, `sound`, `power`, `display`, `appearance`,
`desktop`, `notifications`, `input`, `applications`, `region` and `about`. A
second start shows the page in the window that is already open.

## Architecture

| Page | Where the settings are |
| --- | --- |
| Network, Bluetooth, Sound, Power | The NEXUS services, through `Nexus.System` |
| Displays | KWin through libkscreen: `src/displaysettings`, `src/displayconfig`, `src/kscreenbackend` |
| Appearance | `nexus-os/nexus-shell.conf`, and `plasma-apply-colorscheme` for other applications |
| Desktop, Notifications | `ShellSettings` of `Nexus.ShellKit` |
| Input | `kxkbrc` for layouts (`src/keyboardlayouts`), KWin on D-Bus for mouse and touchpad (`src/pointerdevices`) |
| Applications | `mimeapps.list`, and `kdeglobals` for the terminal |
| Region, About | systemd's `timedate1`, `locale1` and `hostname1` (`src/systemservice`) |

`qml/connect` has the parts for pages that use a NEXUS service, `qml/parts` the
others. Nothing here runs as root. The services ask for authorization.

### Rules

- **Displays.** Changes are collected until Apply. Then the user has 15 seconds
  to keep them. Without an answer, on Escape and when the window is closed the
  old settings come back. If that fails it is tried three times. If the display
  service does not answer within 10 seconds, the countdown starts anyway. The
  last display cannot be switched off.
- **Refused changes.** A control returns to the real value and the page says
  why.
- **Wi-Fi passwords.** They go only to the service. They are not logged, and the
  field forgets them, also for Undo, when the dialog closes. `InvalidArgument`
  from `ConnectWifi` means that the password is missing or wrong, so the dialog
  asks again.
- **Files of KDE.** Only values from a known list are written: layouts of XKB and
  installed applications.

## Dependencies

`Nexus.UI`, `Nexus.ShellKit`, `Nexus.AppKit`, `Nexus.System`; KDE Frameworks
Config, CoreAddons and Service; libkscreen with the package `libkscreen-bin`.
`plasma-apply-colorscheme` is optional.

## Build and test

```sh
cmake --build --preset dev --target nexus-settings
ctest --preset dev -R "tst_(settings|appearance|defaultapp|displays|input|system|network|bluetooth|sound|power|service)"
```

The tests are in `tests/unit/apps/settings` and use mocks of all services on a
private bus. `TestDisplays::changesARealCompositor` is skipped unless it runs in
a Wayland session of KWin with two displays and `QT_QPA_PLATFORM=wayland`.

## Known limitations

- If Settings is killed or crashes during the 15 seconds, the new display
  settings stay.
- Wi-Fi networks that need a user name (WPA Enterprise) can be used only if they
  were saved by another program.
- HDR, colour profiles and variable refresh rate are not offered. They stay as
  they are.
- A pointer setting applies to all mice, or all touchpads, together.
- Some applications show new colours only after a restart.
