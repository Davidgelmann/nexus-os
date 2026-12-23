# Tests

| Folder | What it covers | How to run |
| --- | --- | --- |
| `unit/desktop/` | C++ parsers, saved settings, the shell window with keyboard input | `tools/build-desktop.sh` |
| `unit/qml/` | Theme, WCAG contrast of both palettes, controls | `tools/build-desktop.sh` |
| `unit/tools/` | Script exit codes, dry runs and safety checks | `tools/validate-build.sh --only scripts` |
| `integration/` | `nexus-shell` as a Wayland client of a headless KWin | `tools/validate-build.sh --only wayland` |
| `iso/` | Two root filesystem builds are byte-identical | `tools/container.sh --iso tests/iso/reproducible-rootfs.sh` |
| `system/` | Empty. Virtual machine boot tests start in Phase 2 | |

`tst_shellwindow` saves a picture of every page to `build/dev/screenshots`.
Look at them when you change the interface. They are not compared
automatically.
