# NEXUS Panel

A floating bar at the top of every screen. It shows the launcher button, the
active window, the virtual desktops, the system tray, the system state,
notifications and the clock.

## Architecture

The program `nexus-panel` draws one `PanelWindow` for each screen. All of them
share the popups in `PanelPopups.qml`, so only one popup is open at a time. The
panel itself never takes the keyboard. Popups do, until they close.

| Part | Files | Source of the data |
| --- | --- | --- |
| Window name and menu | `activewindow`, `MenuPopup` | KDE's LibTaskManager |
| Virtual desktops | `virtualdesktops`, `DesktopIndicator` | KDE's LibTaskManager |
| Tray | `statusnotifierwatcher`, `traymodel`, `statusnotifieritem`, `TrayArea` | `org.kde.StatusNotifierItem` |
| Tray menus | `dbusmenu`, `MenuPopup` | `com.canonical.dbusmenu` |
| Indicators and quick settings | `SystemState`, `QuickSettings` | The NEXUS system services |
| Lock and log out | `sessionactions`, `SessionBar` | `org.freedesktop.ScreenSaver`, `org.kde.Shutdown`, `org.kde.LogoutPrompt` |
| Clock and calendar | `minuteclock`, `calendarmonth`, `CalendarPopup` | The system clock and region |

- **Tray registry:** the panel provides `org.kde.StatusNotifierWatcher`. If
  another process already does, the panel uses that one and takes over when it
  ends.
- **System services:** `SystemState.qml` reads them through `Nexus.System`.
  Anything that a service or the hardware does not offer is hidden. After a
  start from a snapshot in the boot menu, the panel says that changes to the
  system will not last.
- **Clock:** a kernel timer wakes the panel at the start of each minute, and
  when the clock is set.

Other components reach the panel over D-Bus as described in
`componentservice.h`. Its views are `quick-settings` and `calendar`. Its status
has `activeWindow`, `currentDesktop`, `trayItems`, `popup` and
`inSnapshot`.

## Keyboard

| Keys | Action |
| --- | --- |
| Meta+A | Quick settings |
| Meta+C | Calendar |
| Arrow keys, Page Up, Page Down, Home | Day, week, month and today in the calendar |
| Arrow keys, Enter | Move in menus, open and leave submenus |
| Escape | Close the popup, or take back a question |

The two shortcuts can be changed in the system settings.

## Build and test

The panel needs LibTaskManager from Plasma, KGlobalAccel, KWindowSystem and
LayerShellQt. The development container has them.

```sh
tools/container.sh cmake --preset dev
tools/container.sh ninja -C build/dev
tools/container.sh ctest --test-dir build/dev -R tst_panel
tools/container.sh tests/integration/session.sh tests/integration/panel.sh
```

The session test uses real windows and virtual desktops. The program
`panel-fakes` in `tests/unit/panel` stands in for the system services and for
an application with a tray item. Add `Dark` to the last command for pictures in
dark mode.

## Known limitations

- The tray, the window menu and the desktop indicator need a mouse or an
  assistive tool. They have no keyboard shortcut.
- Wi-Fi can be switched on and off, but a new network cannot be chosen here.
  The same is true for Bluetooth devices.
- Appearance shows the current mode and opens the NEXUS settings window, which
  is where it is changed.
- Tray items with the status `Passive` are hidden, and there is no list of them.
  Overlay icons and animated attention icons of tray items are not shown.
- With the real services, only the volume was tried, with PipeWire and a virtual
  output. Wi-Fi, Bluetooth, battery and brightness ran with stand-ins only.
