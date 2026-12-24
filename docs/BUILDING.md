# Building

## Requirements

Either of these:

- **Any system with Docker or Podman.** Recommended. On Windows, use WSL 2 with
  Docker, and clone into the Linux file system, not `/mnt/c`.
- **Ubuntu 26.04 on x86_64**, for a native build.

Allow about 4 GB of disk space for the container and builds.

## In the container

```sh
tools/container.sh tools/validate-build.sh   # every check
tools/container.sh tools/build-desktop.sh    # build and unit tests only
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

## Scripts

| Script | Task |
| --- | --- |
| `tools/dev-setup.sh` | Reports or installs development packages |
| `tools/container.sh` | Runs a command in the development container |
| `tools/build-desktop.sh` | Configures, builds and tests the desktop code |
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

Logs are in `build/validation`.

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
