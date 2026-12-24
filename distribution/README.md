# Distribution layer

## Purpose

Everything that turns an Ubuntu base into NEXUS OS, as Debian packages.

**Rule:** settings reach the image through packages, not loose files, so that
installed systems receive later changes through APT.

## Packages

| Package | Content |
| --- | --- |
| `nexus-branding` | System name, logo, wallpaper, Plymouth and GRUB themes |
| `nexus-desktop-defaults` | Global themes NEXUS Dark and NEXUS Light, colour schemes, fonts, splash screen, login screen, network management |
| `nexus-apps` | Files, Terminal, Settings, Control Center, Welcome, Store and Update Center from `apps/` |
| `nexus-shell` | The panel, dock, launcher, notifications, background and NEXUS session from `desktop/` |
| `nexus-desktop` | No files. Depends on the others and on the packages in [`packages/nexus-desktop/packages.txt`](packages/nexus-desktop/packages.txt) |

| Folder | Content |
| --- | --- |
| `build-packages.sh` | Builds all packages |
| `packages/NAME/` | `control`, maintainer scripts, and the lists `install` and `links` of what goes where |
| `defaults/` | Plasma, KWin and SDDM settings |
| `system-config/` | `os-release` and the other files that name the system, network and automatic security updates |
| `apt/`, `flatpak/`, `repositories/` | Empty. Planned: APT policy, Flathub, package repository |

## Build

```sh
tools/container.sh distribution/build-packages.sh --output build/packages
```

The version comes from `VERSION`: `0.1.0-dev` becomes `0.1.0~dev`, which APT
sorts before `0.1.0`. File times are `SOURCE_DATE_EPOCH`. The same sources and
tools give the same bytes.

The script uses `dpkg-deb`, not `debhelper`: apart from one CMake program, the
packages only copy files, and this keeps `debhelper` out of the container.

## Design notes

**System name.** `ID=nexus` with `ID_LIKE="ubuntu debian"` and the code name
`resolute`, which tools need to find the right Ubuntu packages. Ubuntu's
`base-files` owns these files, so `nexus-branding` diverts them with
`dpkg-divert`. `base-files` can still be upgraded, and removing the package
restores the originals. Programs that only accept `ID=ubuntu`, such as some
installation scripts from the web, will refuse to run.

**Defaults.** System settings are in `/etc/xdg` and in the global theme. Settings
of a user always win. `/etc/xdg/kdeglobals` also gets the colours of NEXUS Dark
at build time, because the login screen reads them from there.

**Login screen.** SDDM runs on Wayland with KWin. The theme `nexus` links to the
QML files of Breeze's theme and only has its own settings and pictures.

**Network.** Ubuntu's NetworkManager leaves wired networks alone unless netplan
hands them over. A netplan file in `nexus-desktop-defaults` does that.

**Packages chosen.** APT must run with `APT::Install-Recommends "false"`.
Otherwise Plasma Discover installs `snapd`.

- *No Snap and no Kubuntu packages.* The library `libsnapd-glib` is installed,
  because PipeWire and CUPS link to it. It does nothing without `snapd`.
- *Browser: GNOME Web (`epiphany-browser`).* In Ubuntu 26.04 `firefox` and
  `chromium-browser` only install snaps. Among the real packages, GNOME Web uses
  WebKitGTK, which Ubuntu updates through its security archive. Falkon fits
  Plasma better, but on 23 December 2026 its engine, Qt WebEngine, was still at
  the version of the April release. Firefox would need Mozilla's own APT
  repository or Flathub, which is a decision for the project.
- *Firmware.* `linux-firmware` is about 700 MB to download, partly for ARM
  devices and data centres. Ubuntu's kernel package depends on all of it.
- *Fonts.* `fonts-noto-cjk` adds 61 MB, and without it Chinese, Japanese and
  Korean text is unreadable.

## Known limitations

- **No Flathub.** Discover has Flatpak support but no source configured. The
  definition needs Flathub's signing key, which could not be downloaded in the
  build environment.
- The packages are not signed, and there is no repository for updates.
- Ubuntu's signed GRUB looks for its settings in `EFI/ubuntu`. The installer has
  to take care of that, because the name of the system is no longer Ubuntu.
- `nexus-shell` has no manual page and no icon in its `.desktop` entry.
