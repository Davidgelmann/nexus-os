# NEXUS Update Center

## Purpose

Keeps the system packages and the Flatpak applications up to date, shows what
was installed when, and says whether a bad update can be undone.

## Architecture

| Part | Task |
| --- | --- |
| `JobTracker` | Joins the reply, the signals and the `Jobs` property of a job, in any order |
| `ServiceState` | Values, jobs and failures that both services have in common. Knows no D-Bus |
| `SystemUpdates` | State of the system updates, snapshot before an installation, automatic check |
| `AppUpdates` | State of the Flatpak updates |
| `aptlog`, `HistoryModel` | Reads `/var/log/apt/history.log` and its rotated files in a worker thread |
| `SystemStatus` | Reads `apt-config dump` and PackageKit's result of the last offline update |
| `UpdateOptions` | Own settings in `~/.config/nexus-os/update-center.conf` |
| `Backend.qml` | The only place that calls the NEXUS services or listens to them |

Updates are downloaded now and installed during the next restart
(`PrepareOffline`). Installing at once is the second choice. A job belongs to
the service, so closing the window does not stop it. Only between the snapshot
and the start of the installation the window asks before it closes.

A snapshot is created first if Recovery is supported, unless there is one from
the last 10 minutes.

## Dependencies

The NEXUS services Updates, Flatpak, Power and Recovery (`Nexus.System`), KDE
Archive for `.gz` files, Qt Concurrent. The button for recovery needs
`nexus-control-center`.

## Build and test

It is built with the other applications. The tests are `tst_updatestate`,
`tst_updatehistory` and `tst_updatecenterwindow`. The last one starts
`dbus-daemon` with mock services and saves pictures.

## Known limitations

- The service does not report the installed version of a package, so the list
  shows only the new one. The history shows both.
- The service does not say why an update is held back, so the text names the
  usual reasons.
- The history covers APT only. Flatpak keeps none that can be read as a file.
- The system's own update settings are shown but cannot be changed here.
