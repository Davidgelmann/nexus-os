# NEXUS Update Center

## Purpose

Keeps the system packages and the Flatpak applications up to date, shows what
was installed when, says whether a bad update can be undone, and offers to keep
an older state that was started from the boot menu.

## Architecture

| Part | Task |
| --- | --- |
| `JobTracker` | Joins the reply, the signals and the `Jobs` property of a job, in any order |
| `ServiceState` | Values, jobs and failures that both services have in common. Knows no D-Bus |
| `SystemUpdates` | State of the system updates, what a snapshot changes about them, automatic check |
| `AppUpdates` | State of the Flatpak updates |
| `aptlog`, `HistoryModel` | Reads `/var/log/apt/history.log` and its rotated files in a worker thread |
| `SystemStatus` | Reads `apt-config dump` and PackageKit's result of the last offline update |
| `UpdateOptions` | Own settings in `~/.config/nexus-os/update-center.conf` |
| `Backend.qml` | The only place that calls the NEXUS services or listens to them |

Updates are downloaded now and installed during the next restart
(`PrepareOffline`). Installing at once is the second choice. A job belongs to
the service, so closing the window does not stop it.

The program creates no snapshots. The Recovery service makes one each time
before APT changes packages, also during a restart.

"Up to date" is shown only if the last check worked and is not older than a
week. After a failed or stopped check the program asks for a new one. For the
Flatpak applications the same words need a check that worked while the service
runs, because the service starts with an empty list.

If the next restart goes back to a snapshot, or a snapshot runs now
(`BootedSnapshot`), installing is not offered, because the restart would undo
it. While a restore waits, APT refuses it too.

## Dependencies

The NEXUS services Updates, Flatpak, Power and Recovery (`Nexus.System`), KDE
Archive for `.gz` files, Qt Concurrent. The button for recovery needs
`nexus-control-center`.

## Build and test

It is built with the other applications. `tst_updatestate` and
`tst_updatehistory` need no window. `tst_updatecenterwindow` and
`tst_updatecenterpages` start `dbus-daemon` with mock services, use the real
window and save pictures.

## Known limitations

- The service `Updates` does not say when it failed to read the list of updates.
  Then an empty list looks like no updates until the next check.
- PackageKit reports success if a server cannot be reached for a moment and APT
  keeps the old lists. The program cannot see that.
- The service does not report the installed version of a package, so the list
  shows only the new one. The history shows both.
- The service does not say why an update is held back, so the text names the
  usual reasons.
- The history covers APT only. Flatpak keeps none that can be read as a file.
- The system's own update settings are shown but cannot be changed here.
