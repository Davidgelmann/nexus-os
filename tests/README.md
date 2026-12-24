# Tests

## Purpose

Show that the desktop code, the scripts and the images work, and catch it when
a change breaks them.

## Architecture

| Folder | What it covers | How to run |
| --- | --- | --- |
| `unit/desktop/` | C++ parsers, saved settings, program start, the shell window with keyboard input | `tools/build-desktop.sh` |
| `unit/qml/` | Theme, WCAG contrast of both palettes, controls | `tools/build-desktop.sh` |
| `unit/shellkit/`, `unit/panel/` and so on | Settings, D-Bus, models and windows of the shell components | `tools/build-desktop.sh` |
| `unit/apps/` | The applications: logic, windows with mouse and keyboard, mock services | `tools/build-desktop.sh` |
| `unit/tools/` | Script exit codes, dry runs and safety checks | `tools/validate-build.sh --only scripts` |
| `integration/` | `nexus-shell` as a Wayland client of a headless KWin | `tools/validate-build.sh --only wayland` |
| `integration/` | Glass shaders, drawn with OpenGL under a headless KWin | `tools/validate-build.sh --only glass` |
| `integration/` | The shell components, used with mouse and keyboard in a real KWin session | `tools/validate-build.sh --only session` |
| `integration/apps.sh` | Every application starts, shows its window and closes in a real KWin session | `tools/validate-build.sh --only session` |
| `integration/nexus-session.sh` | Login to NEXUS and back to Plasma with the real systemd units | By hand, see [its guide](../desktop/nexus-session/README.md) |
| `iso/` | Two root filesystem builds with different host settings are byte-identical | `tools/container.sh --iso tests/iso/reproducible-rootfs.sh` |
| `iso/` | The same for the bootable image, plus its boot records | `tools/container.sh --iso tests/iso/reproducible-image.sh` |
| `iso/` | The image boots in QEMU to the NEXUS desktop on Wayland | `tests/iso/boot-image.sh --iso FILE --firmware bios` |
| `unit/installer/` | Installer settings and own modules, with real LUKS key slots in a file | `tools/validate-build.sh --only installer` |
| `unit/system/` | `Nexus.System`, the QML side of the services, with mock services | `tools/build-desktop.sh` |
| `system/installer/` | Real installations in virtual machines: UEFI, BIOS, encrypted, dual boot, Secure Boot, cancel | `tests/system/installer/run.sh` |
| `system/service-packages.sh` | The packages of the services: install, use as a normal user, upgrade, remove, purge | On the host: `tests/system/service-packages.sh` |
| `system/recovery-boot.sh` | A broken update is undone in a virtual machine | See `--help` |

The Rust services have their tests beside the code, in `system/*/tests`. Run them
with `tools/validate-build.sh --only rust-tests`.

CTest runs the C++ and QML folders in `unit/`, `bats` runs `unit/tools/`. The rest
are scripts. `tools/validate-build.sh` runs everything except `iso/` and `system/`.
CI runs that, `reproducible-rootfs.sh` and `boot-image.sh`. Start
`reproducible-image.sh` and `system/` by hand. The installer tests there take one
to two hours without KVM.

`integration/glass-rendering.sh` also saves every page in both modes as
`build/dev/screenshots/glass-*.png`. A frame count as its second argument
records the page changes in `build/dev/screenshots/frames`, one frame every
16 ms of animation time:

```sh
tests/integration/glass-rendering.sh build/dev/tests/integration/tst_glassrendering 24
```

## Boot test

`iso/boot-image.sh` starts an image in QEMU through the firmware and the image's
own boot menu, waits for the desktop and judges what it finds. The virtual
machine has 4 GB of memory, up to 4 CPU cores and no disk. Its network has DHCP
but no way out.

| Option | Effect |
| --- | --- |
| `--iso FILE` | Image to boot, opened read-only. Required |
| `--firmware bios` or `uefi` | SeaBIOS or OVMF. Required |
| `--secure-boot` | With `uefi`: enforces Secure Boot with Microsoft's keys |
| `--usb` | Attaches the image as a USB stick instead of a CD |
| `--output DIR` | Results, default `build/boot-test/FIRMWARE`, with `-secure-boot` and `-usb` added when used |
| `--timeout SECONDS` | Limit for the whole test, default 900 with KVM and 5400 without |
| `--dry-run` | Prints the QEMU command |

`NEXUS_OVMF_DIR` names another folder for the UEFI firmware. The default is
`/usr/share/OVMF`.

| Exit code | Meaning |
| --- | --- |
| 0 | Every check passed |
| 1 | The guest reported, and a check failed |
| 2, 3, 5 | Wrong arguments, missing command or firmware, not enough disk space |
| 7 | No usable report in time, or the guest restarted |
| 8 | QEMU failed |

**Checks.** The right firmware and, if asked for, Secure Boot. systemd finished
starting without a failed unit. An active Wayland session. `kwin_wayland`
and the background, panel, dock, launcher and notifications of the NEXUS shell
run, have their names on the session bus and never restarted. `plasmashell` never
ran. No user unit failed and nothing crashed. The system calls itself NEXUS OS. The final screen is neither
blank nor a text console. Without KVM, a failed user unit is only a finding,
because Plasma's time limits are too short for an emulated CPU. Other facts, such as missing sound or kernel errors, are listed as
findings and do not fail the test.

**Evidence.** The image contains no test code, and its boot entry is not
changed. QEMU passes the collector `iso/boot-image.guest.sh` and two systemd
units to the guest as systemd credentials in the SMBIOS tables. The collector
only reads state and sends a report with a checksum over the second serial port.
`iso/boot-image.py` on the host judges it and takes screenshots through QEMU. The
first serial port carries the guest's journal.

Start with `summary.txt` and `desktop.png` in the results. When the guest never
reported, `screens/` shows how far it came. `result.json` has the same facts for
scripts, `serial.log` the journal.

`unit/tools/boot-image.bats` and `test_boot_image.py` test the script and its
verdicts without a virtual machine.

## Dependencies

The packages in [`tools/packages`](../tools/packages). The development container
has all of them except the `vm` list, because the boot test runs on the host,
where KVM is. The commands above without `tools/container.sh` work on Ubuntu
26.04. On other systems, put `tools/container.sh` in front of them, except for
the boot test. The builds in `iso/` need access to `https://snapshot.ubuntu.com`,
and `reproducible-image.sh` needs about 25 GiB of disk space.

## Known limitations

- `tst_shellwindow` saves a picture of every page to `build/dev/screenshots`.
  Look at them when you change the interface. They are not compared with
  earlier pictures.
- No test uses a real GPU. `integration/glass-rendering.sh` draws with OpenGL,
  but Mesa runs the shaders on the processor. The other tests use Qt's software
  renderer, which shows no glass.
- Nothing tests the blur that the compositor adds behind glass without a
  `GlassScene`.
- The reproducibility tests run both builds on one computer with the same
  container image. They cannot find every difference between two computers.
- Nothing tests the other boot menu entries or real hardware.
- CI does not run `reproducible-image.sh`, which takes two full builds.
- The boot test's virtual machine has no 3D acceleration. Mesa draws the desktop
  on the processor.
- Without KVM, QEMU emulates a CPU without AVX, because emulated AVX makes
  Mesa's software renderer crash.
- `system/installer/` uses a small Ubuntu test image unless it gets a NEXUS
  image with `--iso`.
- No test uses a real radio, battery, backlight, sound card or graphics driver.
  [The hardware test list](../docs/HARDWARE_TESTS.md) is for that.
- `system/service-packages.sh` runs in a container, where Flatpak cannot run its
  triggers and GRUB finds no disk. A stand-in replaces `update-grub`.
