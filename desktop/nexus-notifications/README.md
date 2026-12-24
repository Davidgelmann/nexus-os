# NEXUS Notifications

This program is the notification service of the NEXUS desktop. It shows
notifications as toasts, keeps a history, shows the progress of file jobs, and
draws the on-screen display for volume, brightness and similar changes.

## Architecture

KDE's `libnotificationmanager`, which Plasma also uses, talks to applications.
It owns `org.freedesktop.Notifications` with inhibitions, and KDE's job tracker.
This component decides what the user sees.

| Part | Task |
| --- | --- |
| `NotificationCenter` | Chooses toasts, counts unread notifications, applies do not disturb |
| `NotificationList` | One list for QML, with safe text and actions that take a row |
| `notificationtext` | Turns text from applications into safe markup |
| `QuietTimer` | Ends do not disturb after an hour or at 7:00 |
| `OsdService` | Receives level changes from KDE's daemons |
| `GlobalShortcut` | Meta+N, which the user can change in System Settings |
| `ToastWindow`, `HistoryWindow`, `OsdWindow` | The three surfaces |

### Behaviour

- Up to four toasts appear at once. Critical ones come first and stay until the
  user reacts. The others wait, and a chip shows how many there are.
- Time stands still while the pointer is on a toast or a reply is written.
- A closed toast tells the application why: 1 for expired, 2 for closed by the
  user, 3 for closed by the application or after an action.
- An expired notification stays in the history without its actions. A transient
  one does not.
- Do not disturb sets the inhibition of the notification service, so
  applications can see it. Critical notifications still appear. The others go to
  the history and do not appear later.
- Opening the history marks everything as read.

### Other components

The panel opens the history through `ComponentService` with the view `history`.
The status has `unread` (number), `doNotDisturb` and `serverActive` (both true or
false).

If another program is the notification service, this one logs its name, sets
`serverActive` to false and takes over when that program ends.

### Untrusted text

Titles and names are plain text. The library filters the body once, but it
allows local images. `safeMarkup` filters it again: only bold, italic,
underlined text, line breaks and web or mail links stay. Nothing is loaded and
no link opens without a click. Icons can be a name or a regular file up to 10 MB.

### Why it uses the name org.kde.plasmashell

KDE's volume, brightness and keyboard services send level changes to
`org.kde.osdService` at the fixed address `org.kde.plasmashell`. They have no
setting for another one. This program takes that name only if nobody has it.
A `plasmashell` that runs already keeps it and shows its own display.

## Dependencies

LibNotificationManager from `plasma-workspace-dev`, KGlobalAccel, LayerShellQt,
Qt Quick with Qt Quick Shapes, and `Nexus.ShellKit`.

## Build and test

```
tools/container.sh cmake --preset dev
tools/container.sh ninja -C build/dev
tools/container.sh ctest --test-dir build/dev -R "tst_(notification|quiettimer|osd)"
tools/container.sh tests/integration/session.sh tests/integration/notifications.sh
```

The last command tests the program in a real KWin session and saves pictures in
`build/session/notifications`. Add `dark` for dark mode.

## Known limitations

- The history is kept in memory. It is empty after a restart of this program.
- The service names itself "Plasma" to applications, because the library does.
- The library cuts a body at the first markup error, for example at a link with
  single quotes around its address.
- A notification that has expired and is then replaced changes in the history,
  but does not appear again. Plasma does the same.
- Plasma's options to be quiet during full screen, screen sharing or mirroring
  have no effect yet. The settings for each application and the timeout work.
- While this program has the name `org.kde.plasmashell`, a program that expects
  Plasma's scripting interface there gets an error.
- Changes of several screens at once show the level of the last one.
- Sounds, touch, more than one screen and blur were not tested, because the
  test session has none of them.
