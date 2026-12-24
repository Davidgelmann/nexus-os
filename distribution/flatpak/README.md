# Flathub

`flathub.flatpakrepo` describes the Flathub remote and holds its signing key. It
is the unchanged copy that Ubuntu ships in its package `flatpak` 1.16.6-1 as
`/usr/share/doc/flatpak/examples/flathub.flatpakrepo`. The package was checked
against the signature of the Ubuntu archive.

## How the image gets the remote

A NEXUS package installs the file as
`/usr/share/flatpak/remotes.d/flathub.flatpakrepo`. Flatpak 1.16 reads that
folder and `/etc/flatpak/remotes.d` and adds each remote to the system
installation the first time it opens it. The name of the file is the name of the
remote.

- A change needs root. Run `flatpak --system remotes` once while the image is
  built, or leave it to the system helper after the first login.
- Flatpak notes each remote that it has added in `xa.applied-remotes`. If a
  person deletes Flathub, it stays deleted.
- Without a network the remote is still added. Applications appear after the
  first `Refresh` of the Flatpak service.

`EnableFlathub` of the Flatpak service adds the same file again if the remote was
deleted, and enables it if it was disabled. `system/nexus-flatpak` contains the
file, so both always agree.

Flathub also offers applications that are not free software.
