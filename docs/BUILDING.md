# Building

## Requirements

Either of these:

- **Any system with Docker or Podman.** Recommended. On Windows, use WSL 2 with
  Docker, and clone into the Linux file system, not `/mnt/c`.
- **Ubuntu 26.04 on x86_64**, for a native build.

Allow about 8 GB of disk space for the container and builds. Most of it is for
the Rust services. The bootable image needs 16 GiB more, see
[below](#the-bootable-image).

## In the container

```sh
tools/container.sh tools/validate-build.sh   # every check
tools/container.sh tools/build-desktop.sh    # build and unit tests only
tools/container.sh tools/build-system.sh     # system services and their tests
tools/container.sh system/build-package.sh   # Debian packages of the services
tools/build-iso.sh                           # base root filesystem
tools/build-iso.sh --stage image             # bootable live ISO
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
is installed. They depend on the name of the system, so `nexus-desktop-defaults`
adds Ubuntu's name to the allowed origins. Without that no update would match,
and there would be no error.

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
| `distribution/build-packages.sh` | Builds the NEXUS packages. `tools/build-iso.sh` does this itself |
| `tests/iso/boot-image.sh` | Boots an image in QEMU and checks the desktop |

All of them have `--help`. All but `validate-build.sh` have `--dry-run`;
`tools/build-iso.sh` passes both to `iso/build.sh`.

| Exit code | Meaning |
| --- | --- |
| 0 | Success |
| 1 | A build step or check failed |
| 2 | Wrong arguments |
| 3 | A command or package is missing |
| 4 | Unsupported operating system or CPU |
| 5 | Not enough disk space |
| 6 | Planned for a later phase. No script uses it at the moment |
| 7, 8 | Boot test only: no report from the guest, QEMU failed |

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

## The bootable image

```sh
tools/container.sh --iso installer/calamares-package/build.sh --output iso/output/calamares
tools/build-iso.sh --stage image --cache iso/output/cache --extra iso/output/calamares
```

This writes `iso/output/nexus-os-0.1.0-dev-amd64.iso`, its package list and its
checksums. There is no image to download: building it yourself is the only way to
get one, and it must not be passed on. See
[decision 0005](decisions/0005-live-boot.md).

- **Disk space:** the script requires 16 GiB free for the output, and 16 GiB for
  temporary files. In the container, temporary files are in the storage of
  Docker or Podman. If both are on one disk, the same 16 GiB count for both.
- **`--cache DIR`** keeps the downloaded packages for the next build. `DIR` must
  be inside the repository. APT compares only the size of a file that it finds
  there, so nobody else may be able to write to it. Delete the folder to free the
  space.
- **`--minimal`** leaves out the desktop. It is quicker when you work on the boot
  process.
- **Size and build time:** the image is about 2.1 GB. A build took 7 minutes on a
  machine with 4 cores and a filled cache, and 12 minutes on a GitHub runner
  without one.

All stages and options are in [iso/README.md](../iso/README.md).

## Boot tests

The test runs on the host, not in the container, and needs the packages in
`tools/packages/vm.txt`:

```sh
tools/dev-setup.sh --profile vm --install     # Ubuntu 26.04 only
iso=iso/output/nexus-os-0.1.0-dev-amd64.iso
tests/iso/boot-image.sh --iso "$iso" --firmware bios
tests/iso/boot-image.sh --iso "$iso" --firmware uefi
```

Look at `summary.txt` and `desktop.png` in `build/boot-test/bios` and
`build/boot-test/uefi`. [tests/README.md](../tests/README.md#boot-test) explains
the options, checks and exit codes.

The test uses KVM if `/dev/kvm` is usable, and says which one it chose. Without
KVM, QEMU emulates the CPU, is many times slower and gets a limit of 90 minutes
instead of 15. A Linux host with KVM is suitable. A Windows PC with WSL 2 and
nested virtualization should be, but this has not been tested.

## Trying the image on Windows

**Nobody has tested these steps yet.** Build the image in WSL 2, then copy it to
a Windows folder:

```sh
cp iso/output/nexus-os-0.1.0-dev-amd64.iso /mnt/c/Users/YOUR_NAME/Downloads/
```

The live session needs no virtual disk. Give the virtual machine at least 4 GB of
memory. Everything you change is lost when it stops.

**VirtualBox**

1. Create a virtual machine with the ISO image, type Linux, Ubuntu (64-bit).
2. Turn off the unattended installation. It is made for other systems.
3. Choose 4096 MB of memory or more, 2 processors or more, and no hard disk.
4. For UEFI, turn on EFI in the system settings. Leave it off for BIOS.
5. In the display settings, choose the VMSVGA controller and 128 MB of video
   memory.
6. Start it. If the screen stays black, restart and choose
   "Try NEXUS OS (safe graphics)".

The image has no VirtualBox guest tools, so there is no shared clipboard.

**QEMU for Windows**, in PowerShell from the folder with the image, using BIOS:

```powershell
& "C:\Program Files\qemu\qemu-system-x86_64.exe" -machine q35 -accel whpx -m 4096 -smp 4 `
  -device virtio-vga -device qemu-xhci -device usb-tablet `
  -cdrom nexus-os-0.1.0-dev-amd64.iso
```

`-accel whpx` needs the Windows feature "Windows Hypervisor Platform". Without
that option QEMU emulates the CPU and is very slow. Add `-cpu Nehalem` in that
case, for the reason given in [tests/README.md](../tests/README.md#known-limitations).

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
- **`Not enough disk space` in the image build:** the message names the folder.
  For `/tmp`, free space in the storage of Docker or Podman.
- **The boot test ends with exit code 7:** look at the last picture in
  `screens/`, then at `serial.log`. On a slow computer, raise `--timeout`.
- **`\r: command not found`:** the files have Windows line endings. Clone again
  inside WSL. `.gitattributes` keeps new clones correct.
