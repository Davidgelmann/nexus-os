# NEXUS Dock

A floating glass dock at the bottom of every screen. It shows the pinned
applications, then the other running ones, and a button for the launcher.

## Use

| Input | Result |
| --- | --- |
| Left click | Starts the application or shows its window. Minimises the window if it is already active. Goes to the next window if there are several. |
| Middle click | Opens a new window. |
| Wheel | Goes through the windows. |
| Drag | Changes the order. A running application that is dropped among the pinned ones becomes pinned. |
| Drop a file | Opens it with that application. |
| Right click | Opens the menu. Arrow keys, Return and Escape work there. Beside the icons it has the switch for automatic hiding. |
| Meta+1 to Meta+9 | The same as a click on that entry. |

The line below an icon shows its state: a dot for each window up to three, a
bar when the application is active, a hollow dot when all windows are
minimised, and a moving bar while it starts.

## Architecture

- `DockModel` turns KDE's `TasksModel` into one entry for each application.
  `TasksModel` replaces rows when a launcher becomes a window. `DockModel`
  keeps the entry, so its icon stays and can animate. It also holds the logic
  of clicks, dragging and menus.
- `pinnedapps` has the rules for the saved list. Applications that are not
  installed are hidden but stay in the settings.
- `dockmenu` builds the menu from the state of an entry.
- `TaskIcon` draws icons, also those that only a window has.
- `DockShortcuts` registers the shortcuts with KWin.
- `DockWindow.qml` is the transparent layer-shell window of one screen. It has
  a fixed size and only takes clicks on the glass and on the edge below it.
- `DockBar.qml` is everything visible. Its first comment explains the hover
  effect.

The dock reads and writes `dock/pinnedApps`, `dock/autoHide` and
`dock/iconSize` in `~/.config/nexus-os/desktop.conf` through `ShellSettings`.
`Show` on its D-Bus interface brings a hidden dock back for three seconds.

## Dependencies

Qt 6.10, LayerShellQt, LibTaskManager from Plasma, and KGlobalAccel, KService
and KWindowSystem from KDE Frameworks 6. KWin only tells the dock about windows
because the installed desktop file asks for it. KDE also needs an
`applications.menu` file, which Plasma installs, or it finds no applications.

## Build and test

```
tools/container.sh cmake --preset dev
tools/container.sh cmake --build --preset dev
tools/container.sh ctest --test-dir build/dev -R dock
tools/container.sh tests/integration/session.sh tests/integration/dock.sh
```

The last command drives the dock in a real KWin session.

## Known limitations

- The dock does not take the keyboard. Without a mouse, use the shortcuts.
- Meta+1 to Meta+9 also belong to Plasma's own task bar. Only one of them can
  have the keys when both run.
- Icons shrink down to 16 px. If even that is too wide, the ends are cut off.
- All docks show the windows of all screens and virtual desktops.
- The order of applications that are not pinned lasts until the dock ends.
