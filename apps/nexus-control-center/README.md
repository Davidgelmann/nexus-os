# NEXUS Control Center

## Purpose

Shows the state of the computer: an overview with everything that needs
attention, live graphs, running programs, disks and cleaning up, hardware with
additional drivers, whether games can run, and system snapshots.

## Architecture

| Part | Content |
| --- | --- |
| `src/procparser` | Reads the formats of `/proc`. No file access, so tests feed it any text |
| `src/systemsample`, `src/systemmonitor` | One sample of `/proc` and `/sys` a second, off the interface thread, and a minute of history |
| `src/processreader`, `src/processmodel` | The list of programs, every two seconds while its page is visible |
| `src/processcontrol` | Ends programs |
| `src/processrole` | Names of the programs that the session or the desktop needs |
| `src/filesystems`, `src/storagemonitor` | Mounted file systems, disks from UDisks2, cache and trash |
| `src/foldercleaner` | Counts and empties a folder |
| `qml/GamingChecks.qml` | Texts for the checks of the Gaming service, by ID and state |
| `src/exposurewatch` | Whether the window can be seen. Nothing is measured while it cannot |
| `qml/*Page.qml` | One page each. `Main.qml` holds the monitors and services they share |

Hardware, gaming, updates and snapshots come from the NEXUS services through
`Nexus.System`. Without a service its page says so, the overview names what was
not checked, and both recover by themselves.

### Safety

- **Ending programs:** only those of the user, never process 1 or Control Center
  itself. A pidfd is opened before the start time is compared, so the signal
  cannot reach a new process with the same number. Programs that the session or
  the desktop needs get a warning of their own. Force is offered only after
  asking did not help.
- **Emptying the cache:** walks through open folders and never follows a symbolic
  link or enters another mount. It refuses a cache folder that belongs to someone
  else, that is or contains the home folder, or that is, contains or lies in
  the folders for documents, settings, application data and so on.
- **Installing for games:** the service decides what is installed, and the page shows
  its list before it asks for anything. Nothing is offered in a live session.
- **Snapshots:** going back and deleting ask first. The service does the work and
  asks for permission. No snapshot can be made while a snapshot is running or
  one waits for the restart.

## Dependencies

`Nexus.UI`, `Nexus.ShellKit`, `Nexus.AppKit`, `Nexus.System`, Qt Concurrent,
Qt D-Bus, Qt Quick Shapes and KIO. Linux 5.8 or later. UDisks2, the NEXUS
services and the Update Center are optional.

## Build and test

```sh
cmake --build --preset dev --target nexus-control-center
ctest --preset dev -R 'tst_(controlcenter|processes|storage|systemmonitor)'
```

`--page NAME` opens a page: `overview`, `performance`, `processes`, `storage`,
`hardware`, `gaming` or `recovery`. The tests use mocks of the services and of UDisks2. Two
checks are skipped without the rights they need: programs of
other users (root) and bind mounts (`CAP_SYS_ADMIN`).

## Known limitations

- The programs that the session needs are known by name, so a new one gets only
  the ordinary warning.
- The size of a cache counts files with several names only when the last name
  goes, so it can be too low.
- Network file systems are not listed.
- A disk fault is noticed when the program starts or a disk comes or goes, not
  while it runs.
- The Gaming page looks at the computer, not at single games. It offers the launch
  options without checking that `nexus-game` is installed.
- Graphics load is not shown, only its temperature.
