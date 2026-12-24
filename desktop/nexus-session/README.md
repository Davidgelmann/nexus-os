# NEXUS session

## Purpose

Adds the entry "NEXUS" to the login screen. That session starts KWin and the
Plasma services, and runs the NEXUS components in place of `plasmashell`. The
normal Plasma session stays as it is.

## Try it

You need Ubuntu 26.04 with `plasma-workspace` and `plasma-session-wayland`.

```sh
cmake --preset release
cmake --build --preset release
sudo cmake --install build/release
```

This installs to `/usr/local`. Log out, choose "NEXUS" on the login screen and
log in.

## Go back

Log out and choose "Plasma (Wayland)". Your colours and shortcuts are given back
when you log out of NEXUS. If NEXUS could not end properly, for example after a
power cut, the next Plasma login gives them back before KWin starts. If that did
not work, run this in the Plasma session and log in again:

```sh
nexus-session-sync --leave
```

To remove NEXUS, delete the files listed in `build/release/install_manifest.txt`:

```sh
xargs -d '\n' sudo rm -- < build/release/install_manifest.txt
systemctl --user daemon-reload
```

If the NEXUS session does not work at all, press Ctrl+Alt+F3, log in on the text
console, and read `journalctl --user -b`.

## Architecture

1. The login screen runs `nexus-session`. It sets `XDG_SESSION_DESKTOP=NEXUS`,
   puts `share/nexus-os/config` in front of `XDG_CONFIG_DIRS` and runs Plasma's
   `startplasma-wayland`.
2. `startplasma-wayland` sends its environment to systemd and then starts
   `plasma-workspace-wayland.target`.
3. A drop-in keeps `plasma-plasmashell.service` out of a NEXUS session. Another
   one adds `nexus-shell.target`, whose units run only in a NEXUS session.

The session name is an `XDG_` variable for a reason. `startplasma-wayland`
removes old `XDG_` variables from systemd at each login, so a crashed NEXUS
session cannot leave you with a Plasma session without a panel.

| Unit | Task |
| --- | --- |
| `nexus-session-state.service` | Before KWin starts and after it ends: exchanges colours and shortcuts |
| `nexus-session-recover.service` | Gives them back at the next Plasma login when NEXUS did not end properly |
| `nexus-background`, `nexus-panel`, `nexus-dock`, `nexus-launcher`, `nexus-notifications` | One service for each component. Restarts it after a crash, at most five times a minute |
| `nexus-theme-sync.service` | Applies the NEXUS colour mode to Plasma applications |

`nexus-session-sync` does the work of the first and the last one:

- **Colours:** it runs `plasma-apply-colorscheme` with `NexusLight` or
  `NexusDark`. The colour mode "System" keeps the brightness that Plasma has.
- **Shortcuts:** KWin gives a key to one program only, even when that program is
  not running. The shortcuts of `plasmashell`, among them the Meta key, are
  therefore moved to `~/.local/state/nexus-os/parked-shortcuts.conf` during a
  NEXUS session, and those of NEXUS during a Plasma session.

The file `~/.local/state/nexus-os/session-active` exists until everything was
given back. A normal Plasma login checks for that file and runs nothing else.

The files in `config/` are defaults. The user's own settings win, except for the
splash screen and the systemd start, which this session cannot work without.

The component units have no sandbox options. Applications that are started from
the dock would inherit them, and `sudo` would stop working there.

### Colour schemes

`color-schemes/*.colors` are made from the palettes in `Nexus.UI`. A test fails
when they differ. After a change of a palette, write them again:

```sh
tools/container.sh env NEXUS_UPDATE_COLOR_SCHEMES=1 QT_QPA_PLATFORM=offscreen \
    build/dev/tests/unit/background/tst_colorschemes
```

## Build options

`NEXUS_SYSTEMD_USER_UNIT_DIR` (default `lib/systemd/user`), `NEXUS_STARTPLASMA`
and `NEXUS_PLASMA_DBUS_RUNNER`. The last two are the paths of Ubuntu's Plasma
programs.

## Test

The unit tests run with the build. `tests/integration/nexus-session.sh` logs in
to Plasma, to NEXUS and to Plasma again with the real units. Run it as root in a
virtual machine or container that you can throw away, which has booted systemd
and has Plasma, `xvfb`, `imagemagick` and NEXUS installed. A container without
`CAP_SYS_NICE` also needs `setcap -r /usr/bin/kwin_wayland`. CI does not run this
test yet.

## Known limitations

- The session has been tested with KWin inside a virtual X server. It has not
  been tested from a login screen or on real graphics hardware.
- Plasma widgets, activities and desktop icons do not exist in this session.
- The colour mode "System" does not follow Plasma's day and night switch.
