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
| `integration/` | Glass shaders, drawn with OpenGL under a headless KWin | `tools/validate-build.sh --only glass` |
| `iso/` | Two root filesystem builds with different host settings are byte-identical | `tools/container.sh --iso tests/iso/reproducible-rootfs.sh` |
| `unit/installer/` | Installer settings and own modules, with real LUKS key slots in a file | `tools/validate-build.sh --only installer` |
| `system/installer/` | Real installations in virtual machines: UEFI, BIOS, encrypted, dual boot, Secure Boot, cancel | `tests/system/installer/run.sh` |

CTest runs the first two folders, `bats` runs `unit/tools/`. The rest are
scripts. `tools/validate-build.sh` runs everything except `iso/` and `system/`. CI does
not run `system/`, because it takes one to two hours without KVM.

`integration/glass-rendering.sh` also saves every page in both modes as
`build/dev/screenshots/glass-*.png`. A frame count as its second argument
records the page changes in `build/dev/screenshots/frames`, one frame every
16 ms of animation time:

```sh
tests/integration/glass-rendering.sh build/dev/tests/integration/tst_glassrendering 24
```

## Dependencies

The packages in [`tools/packages`](../tools/packages), which the development
container has, except the `vm` list for later boot tests. The commands above without `tools/container.sh` work on Ubuntu
26.04. On other systems, put `tools/container.sh` in front of them. The `iso/`
test needs access to `https://snapshot.ubuntu.com`.

## Known limitations

- `tst_shellwindow` saves a picture of every page to `build/dev/screenshots`.
  Look at them when you change the interface. They are not compared with
  earlier pictures.
- No test uses a real GPU. `integration/glass-rendering.sh` draws with OpenGL,
  but Mesa runs the shaders on the processor. The other tests use Qt's software
  renderer, which shows no glass.
- Nothing tests the blur that the compositor adds behind glass without a
  `GlassScene`.
- The `iso/` test runs both builds on one computer with the same container
  image. It cannot find every difference between two computers.
- `system/installer/` uses a small Ubuntu test image unless it gets a NEXUS
  image with `--iso`.
