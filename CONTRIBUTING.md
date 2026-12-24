# Contributing

## Workflow

1. Create a branch from `main`: `feature/...`, `fix/...` or `docs/...`.
2. Make focused commits. Start the subject with a verb: "Add dock autohide".
3. Run `tools/container.sh tools/validate-build.sh`. Every line must say PASS.
   If you changed `iso/` or `distribution/`, also run these, the last one with
   `bios` and with `uefi`:

   ```sh
   tools/container.sh --iso tests/iso/reproducible-rootfs.sh
   tools/container.sh --iso tests/iso/reproducible-image.sh
   tests/iso/boot-image.sh --iso FILE --firmware bios
   ```

   If you changed packaging in `system/`, build the packages and run
   `tests/system/service-packages.sh`.
4. Open a pull request. CI must pass before it merges.

`main` stays buildable. Do not commit to it directly.

Do not upload an image anywhere, also not as a CI artifact or a release. See
[decision 0005](docs/decisions/0005-live-boot.md).

## Code rules

- **C++:** C++20, formatted by `clang-format`. Compiler and `clang-tidy` warnings
  are errors.
- **QML:** formatted by `qmlformat`, no `qmllint` warnings. Take colours, sizes
  and durations from `Theme`. Every control works from the keyboard.
- **Shell:** Bash with `set -euo pipefail`, passing `shellcheck` and `shfmt`.
  Source `tools/lib/common.sh` and use its exit codes. Do not write
  `value="$(command)" && next`: Bash ignores a failure of `command` there.
- **Rust:** `cargo fmt`, and no `cargo clippy` warnings. No `unsafe`, and no
  `unwrap` or `panic` outside tests. A changed D-Bus interface also changes its
  file in `system/interfaces`, which the tests compare.
- Unfinished features say so and fail clearly. No placeholder results.
- A bug fix comes with a test that failed before it.

## Decisions

A change to a core technology needs a new file in `docs/decisions` that states
the context, the decision and its consequences. Do not rewrite old decisions.
Add a new one that supersedes them.

## Structure

The layout follows the original project plan, which is not in this repository,
with these additions:

| Addition | Reason |
| --- | --- |
| `desktop/nexus-ui/` | The theme must be shared by the shell and all applications |
| `tools/lib/`, `tools/packages/`, `tools/container/` | One source for script helpers, package names and the build container |
| `CMakeLists.txt`, `CMakePresets.json` in the root | One build for the shell, applications and tests |
