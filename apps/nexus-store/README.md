# NEXUS Store

## Purpose

Finds, installs and removes applications from Flathub and other Flatpak sources
and from the Ubuntu archive. An application that both have is shown once, with a
choice of the source.

## Architecture

| Part | Task |
| --- | --- |
| `Catalogue` | Reads the AppStream data of both sources from disk in a worker thread |
| `SourceBackend` | What a source can do: tell what is installed, install, remove, refresh |
| `AptSource` | Ubuntu packages through PackageKit |
| `FlatpakSource` | Flatpak applications through the NEXUS service `Flatpak`. Knows no D-Bus |
| `FlatpakBridge.qml` | The only place that calls the NEXUS service or listens to it |
| `JobQueue` | Runs one change at a time for each source and shows how it goes |
| `Store`, `ApplicationDetails` | What the pages show |
| `markup`, `applicationid`, `RemoteImage` | Make text, IDs and pictures of strangers harmless |

No part runs as root. PackageKit and Flatpak ask polkit for permission. Every
change through PackageKit carries the flag `only-trusted`, so unsigned packages
are refused, and the hint `interactive=true`, so a password can be asked for.

Each change of Ubuntu packages is simulated first:

- An installation that would remove something else is refused.
- The dialog for a removal lists the other packages that go away. If the list
  has grown by the time of the removal, nothing is removed.
- Packages that the system needs cannot be removed. These are the ones that APT
  calls essential and those in `essentialpackages.cpp`.

Texts of a catalogue are shown as plain text and cut at fixed lengths.
Screenshots load only over https, without cookies, up to a fixed size, and only
as PNG, JPEG or WebP. Icons come from the icon theme or from files, never from
the network. A Flatpak is installed only if its ref has the ID on the page.

An `appstream:` address or an ID given at the start opens that application.

## Dependencies

PackageKit (`packagekitqt6`), AppStreamQt, Qt Network and Concurrent, and the
NEXUS service Flatpak (`Nexus.System`).

## Build and test

It is built with the other applications. The tests use the real PackageKit
library with a pretended service, and a pretended Flatpak service.
`tst_realpackagekit` asks the real PackageKit daemon and APT for facts and
simulations. It needs root in a container and is skipped elsewhere.
`tst_storewindow` and `tst_storechanges` use the real window and save pictures.

## Known limitations

- System updates are not here but in the Update Center.
- Closing the window does not stop work of the Flatpak service, but a new window
  does not show it.
- Neither service has a name for "no space" or "no network" in Flatpak errors,
  so these are recognised by the English text of the message.
- Flatpak permissions of an application are not shown before it is installed.
- An application whose installation would remove another package cannot be
  installed here.
