# Installer launcher

## Purpose

Starts Calamares from the live desktop with root rights for that one program.

## Architecture

| File | Installed as | Runs as |
| --- | --- | --- |
| `nexus-installer.desktop` | `/usr/share/applications/` | |
| `nexus-installer.sh` | `/usr/bin/nexus-installer` | Desktop user |
| `io.github.davidgelmann.NexusInstaller.policy` | `/usr/share/polkit-1/actions/` | |
| `run-as-root.sh` | `/usr/libexec/nexus-installer/run-as-root` | Root, through `pkexec` |

- **Rights:** the polkit action covers only `run-as-root`, and only for the
  person at the screen. It asks for no password, because the live user has
  none. `sudo` is not used.
- **Live session only:** both parts stop unless
  `/cdrom/casper/filesystem.squashfs` exists.
- **One at a time:** a lock on `/run/nexus-installer.lock` stops a second start.
- **Sleep:** `systemd-inhibit` blocks sleep and the lid switch while it runs.

## Display access

Calamares draws directly on Wayland. The launcher passes the path of the
compositor's socket. The root part accepts it only if it is a socket in
`/run/user/<caller>/` that belongs to the caller. Root may open that socket, so
no X11 permission has to be given away. In an X11 session, `pkexec` passes
`DISPLAY` and `XAUTHORITY` on.

The root part sets its own `XDG_RUNTIME_DIR` and Qt style, and has no session
D-Bus. It therefore does not follow the desktop's dark mode.

## Known limitations

- Calamares runs as root as a whole, including its window. It has no split
  between window and root helper.
