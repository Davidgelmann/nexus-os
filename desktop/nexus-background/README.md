# NEXUS background

## Purpose

`nexus-background` draws the desktop background: the NEXUS wallpaper or a
picture of the user. A right click opens a small menu. There are no desktop
icons.

## Architecture

| File | Task |
| --- | --- |
| `qml/Main.qml` | One window for each screen, and one menu for all of them |
| `qml/BackgroundWindow.qml` | Window on the background layer. It never takes the keyboard |
| `qml/DesktopPicture.qml` | Loads the picture at screen size, fades between pictures, falls back to the wallpaper |
| `qml/Wallpaper.qml` | The NEXUS wallpaper. Replace the gradient here |
| `qml/DesktopMenu.qml`, `qml/MenuEntry.qml` | The menu |
| `src/picturechooser.*` | File dialog through the XDG desktop portal |
| `src/applicationlookup.*` | Finds the settings modules that are installed |

The picture is stored as `background/picture` in
`~/.config/nexus-os/desktop.conf`, through `ShellSettings.backgroundPicture`.
An empty value shows the NEXUS wallpaper.

Other components can open the menu over D-Bus with `Show("menu")`. The arrow
keys, Return and Escape work in it.

## Dependencies

`Nexus.ShellKit`, Qt D-Bus and KService. The file dialog needs a portal, for
example `xdg-desktop-portal-kde`. The settings entries appear only when the
`systemsettings` modules are installed.

## Build and test

```sh
tools/container.sh tools/build-desktop.sh
tools/container.sh tests/integration/session.sh tests/integration/background.sh
```

## Known limitations

- A picture that is replaced under the same name shows after the next start.
- Animated pictures show their first frame only.
- All screens show the same picture.
- The file dialog has been tested with a stand-in for the portal only.
