# Building

## Requirements

Either of these:

- **Any system with Docker or Podman.** Recommended. On Windows, use WSL 2 with
  Docker, and clone into the Linux file system, not `/mnt/c`.
- **Ubuntu 26.04 on x86_64**, for a native build.

Allow about 8 GB of disk space for the container and builds. Most of it is for
the Rust services.

## In the container

```sh
tools/container.sh tools/validate-build.sh   # every check
tools/container.sh tools/build-desktop.sh    # build and unit tests only
tools/container.sh tools/build-system.sh     # system services and their tests
tools/container.sh system/build-package.sh   # Debian packages of the services
tools/build-iso.sh                           # base root filesystem
```

The first run builds the container image and downloads about 550 MB. The image
is rebuilt when a package list changes.

Commands run with your own user and group ID, so new files belong to you. The
container knows this ID as `nexus`, through two small account files that
`tools/container.sh` creates in the temporary folder and removes afterwards.
`tools/build-iso.sh` is the exception: it runs as root, and with Docker its
output belongs to root.

## Natively on Ubuntu 26.04

```sh
tools/dev-setup.sh                 # reports missing packages, changes nothing
tools/dev-setup.sh --install       # asks, then installs them with APT
tools/build-desktop.sh
build/dev/desktop/nexus-shell/nexus-shell
```

WSL 2 with Ubuntu 26.04 and WSLg should also show the prototype window. This
has not been tested.

## Packages of the services

`system/build-package.sh` writes two packages to `build/packages`. The same
commit gives the same files.

| Package | Content |
| --- | --- |
| `nexus-services` | The services on the session bus, their systemd user unit, Flathub as a Flatpak source |
| `nexus-recovery` | Snapshots and restore on the system bus, the APT hook, the GRUB menu |

An image has to install both, with recommended packages. These bring drivers,
Wi-Fi, automatic security updates and `dracut` or `initramfs-tools`. `nexus-recovery` calls
`update-grub` when it is installed on a running system. In an image build or in
the installer's chroot it does not, because the boot loader is set up later.

Automatic security updates are Ubuntu's default as soon as `unattended-upgrades`
is installed. They depend on the name of the system: an image whose `os-release`
has another `ID` or code name also needs `Unattended-Upgrade::Allowed-Origins`
with `Ubuntu:resolute-security`. Otherwise no update matches, without any error.

This installs, uses and removes both packages in a throw-away container. Run it
on the host, not in the development container:

```sh
tests/system/service-packages.sh
```

## Scripts

| Script | Task |
| --- | --- |
| `tools/dev-setup.sh` | Reports or installs development packages |
| `tools/container.sh` | Runs a command in the development container |
| `tools/build-desktop.sh` | Configures, builds and tests the desktop code |
| `tools/build-system.sh` | Builds and tests the Rust services |
| `system/build-package.sh` | Builds the packages of the services |
| `tools/build-iso.sh` | Runs `iso/build.sh` in the container |
| `installer/build-package.sh` | Builds the `nexus-installer` package |
| `installer/calamares-package/build.sh` | Builds the patched Calamares packages, in a container only |
| `tests/system/installer/run.sh` | Installs in virtual machines and starts the result |
| `tools/validate-build.sh` | Runs all checks, or one with `--only NAME` |

All of them have `--help`. All but `validate-build.sh` have `--dry-run`.

| Exit code | Meaning |
| --- | --- |
| 0 | Success |
| 1 | A build step or check failed |
| 2 | Wrong arguments |
| 3 | A command or package is missing |
| 4 | Unsupported operating system or CPU |
| 5 | Not enough disk space |
| 6 | Planned for a later phase |

## Checks

| Name | Checks |
| --- | --- |
| `structure` | Required files, executable scripts, line endings |
| `shell-lint`, `shell-format` | `shellcheck`, `shfmt` |
| `cpp-format`, `qml-format` | `clang-format`, `qmlformat` |
| `installer` | Python `unittest`, `installer/build-package.sh` |
| `desktop-entry` | `desktop-file-validate` |
| `scripts` | Script tests with `bats` |
| `build` | Compile with warnings as errors, unit tests |
| `qml-lint`, `cpp-lint` | `qmllint`, `clang-tidy` |
| `wayland` | Prototype starts under a headless KWin |
| `glass` | Glass shaders render correctly with OpenGL under a headless KWin |
| `rust-format`, `rust-lint` | `cargo fmt`, `cargo clippy` with warnings as errors |
| `rust-tests` | `cargo test` for all services, on private buses |

Logs are in `build/validation`. `--skip NAME` leaves a check out. The Rust checks
download crates from crates.io into `build/cargo-home`. Set `CARGO_HOME` to use
another folder. Tests that need a privileged container print `SKIPPED` here and
count as passed.

## Boot tests

Phase 2 images will be tested in QEMU. That needs `/dev/kvm` to be practical.
Without it, QEMU emulates the CPU and is many times slower. A Linux host with
KVM or a Windows PC with WSL 2 and nested virtualization is suitable.

## Troubleshooting

- **`kwin_wayland: Operation not permitted`:** the container lacks
  `CAP_SYS_NICE`. Start it through `tools/container.sh`.
- **`Could not get password database information`:** the container was started
  without the account files. Start it through `tools/container.sh`.
- **The engine cannot mount files from `/tmp`:** set `TMPDIR` to a folder that
  it can read, for example one in your home folder.
- **Proxy or private certificate authority:** pass engine options through
  `NEXUS_CONTAINER_ARGS` and `NEXUS_CONTAINER_RUN_ARGS`. See
  `tools/container.sh --help`.
- **`\r: command not found`:** the files have Windows line endings. Clone again
  inside WSL. `.gitattributes` keeps new clones correct.
