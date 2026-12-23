# Tests

## Purpose

Show that the desktop code, the scripts and the root filesystem build work,
and catch it when a change breaks them.

## Architecture

| Folder | What it covers | How to run |
| --- | --- | --- |
| `unit/desktop/` | C++ parsers, saved settings, program start, the shell window with keyboard input | `tools/build-desktop.sh` |
| `unit/qml/` | Theme, WCAG contrast of both palettes, controls | `tools/build-desktop.sh` |
| `unit/tools/` | Script exit codes, dry runs and safety checks | `tools/validate-build.sh --only scripts` |
| `integration/` | `nexus-shell` as a Wayland client of a headless KWin | `tools/validate-build.sh --only wayland` |
| `iso/` | Two root filesystem builds with different host settings are byte-identical | `tools/container.sh --iso tests/iso/reproducible-rootfs.sh` |
| `system/` | Empty. Virtual machine boot tests start in Phase 2 | |

CTest runs the first two folders, `bats` runs `unit/tools/`. The rest are
scripts. `tools/validate-build.sh` runs everything except `iso/`. CI runs both.

## Dependencies

The packages in [`tools/packages`](../tools/packages), which the development
container has, except the `vm` list for later boot tests. The commands above without `tools/container.sh` work on Ubuntu
26.04. On other systems, put `tools/container.sh` in front of them. The `iso/`
test needs access to `https://snapshot.ubuntu.com`.

## Known limitations

- `tst_shellwindow` saves a picture of every page to `build/dev/screenshots`.
  Look at them when you change the interface. They are not compared with
  earlier pictures.
- Everything is rendered in software. No test uses a real GPU.
- The `iso/` test runs both builds on one computer with the same container
  image. It cannot find every difference between two computers.
- Nothing tests booting or installing, because neither exists yet.
