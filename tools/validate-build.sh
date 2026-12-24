#!/usr/bin/env bash
# Runs the project's automated checks and prints one result line for each.
#
# Usage: tools/validate-build.sh [--only NAME]... [--skip NAME]... [--allow-missing] [--list]
#
#   --only NAME      run this check, may be repeated
#   --skip NAME      leave this check out, may be repeated
#   --allow-missing  report checks with missing tools as skipped, not failed
#   --list           list the check names
#   -h, --help       show this help
#
# Checks that need a build use build/dev and bring it up to date first. Nothing
# outside build/ is written. The Rust checks download the crates that
# system/Cargo.lock names into build/cargo-home, or into CARGO_HOME if it is set.
#
# Exit codes: 0 all passed, 1 a check failed, 2 usage, 3 a tool is missing.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/lib/common.sh"

readonly ALL_CHECKS=(structure shell-lint shell-format cpp-format qml-format desktop-entry scripts installer build qml-lint cpp-lint wayland glass session rust-format rust-lint rust-tests)

selected=()
skipped=()
allow_missing=0
while [[ $# -gt 0 ]]; do
    case "$1" in
    --only | --skip)
        name="$(option_value "$@")"
        [[ " ${ALL_CHECKS[*]} " == *" $name "* ]] || die "$EXIT_USAGE" "Unknown check: $name"
        if [[ "$1" == --only ]]; then selected+=("$name"); else skipped+=("$name"); fi
        shift 2
        ;;
    --allow-missing) allow_missing=1 && shift ;;
    --list) printf '%s\n' "${ALL_CHECKS[@]}" && exit 0 ;;
    -h | --help) print_help "$0" && exit 0 ;;
    *) die "$EXIT_USAGE" "Unknown option: $1" ;;
    esac
done
[[ ${#selected[@]} -gt 0 ]] || selected=("${ALL_CHECKS[@]}")

cd -- "$REPO_ROOT"
# Ubuntu keeps the Qt 6 tools out of PATH.
PATH="$PATH:/usr/lib/qt6/bin"

# Files made by builds and tests are left out.
find_files() {
    find branding desktop distribution system apps installer iso tests tools \
        \( -name output -o -name target -o -name __pycache__ \) -prune -o -type f "$@" -print0
}
mapfile -d '' -t shell_files < <(find_files -name '*.sh')
# Scripts whose names are given by Debian, APT and GRUB.
shell_files+=(system/packaging/*/{postinst,prerm,postrm} system/nexus-recovery/data/{apt-hook,15_nexus-recovery,initramfs-hook,initramfs-script})
mapfile -d '' -t cpp_files < <(find_files \( -name '*.cpp' -o -name '*.h' \))
mapfile -d '' -t cpp_sources < <(find_files -name '*.cpp')
mapfile -d '' -t qml_files < <(find_files -name '*.qml')

need() { require_commands "$@"; }

check_structure() {
    local path status=0
    for path in README.md LICENSE CONTRIBUTING.md SECURITY.md VERSION \
        docs/{ARCHITECTURE,ROADMAP,BUILDING,INSTALLATION,DESIGN_SYSTEM}.md docs/decisions \
        branding desktop system apps distribution installer iso tests tools; do
        [[ -e "$path" ]] || { echo "missing: $path" && status=1; }
    done
    for path in "${shell_files[@]}"; do
        [[ "$path" == tools/lib/* || -x "$path" ]] || { echo "not executable: $path" && status=1; }
        ! grep -q $'\r' -- "$path" || { echo "Windows line endings: $path" && status=1; }
    done
    return "$status"
}

check_shell-lint() { need shellcheck && shellcheck -x -- "${shell_files[@]}"; }
check_shell-format() { need shfmt && shfmt -d -- "${shell_files[@]}"; }
check_cpp-format() { need clang-format && clang-format --dry-run --Werror -- "${cpp_files[@]}"; }

check_qml-format() {
    need qmlformat
    local file status=0
    for file in "${qml_files[@]}"; do
        qmlformat -- "$file" | diff -u --label "$file" --label "$file (formatted)" -- "$file" - || status=1
    done
    return "$status"
}

check_desktop-entry() {
    need desktop-file-validate
    # SDDM themes describe themselves in a file of this name, in another format.
    find_files -name '*.desktop' -not -path '*/sddm/metadata.desktop' | xargs -0 -r desktop-file-validate
}

check_scripts() { need bats && bats tests/unit/tools; }
check_installer() {
    need python3 cryptsetup dpkg-deb
    python3 -B -m unittest discover -s tests/unit/installer
    installer/build-package.sh --output build/packages
}
check_build() { tools/build-desktop.sh; }

# An existing build may be older than the sources, so this always runs.
ensure_build() { tools/build-desktop.sh --no-tests; }

check_qml-lint() {
    need qmllint cmake
    ensure_build
    cmake --build --preset dev --target all_qmllint
}

check_cpp-lint() {
    need clang-tidy
    ensure_build
    printf '%s\0' "${cpp_sources[@]}" | xargs -0 -n 1 -P "$(nproc)" clang-tidy --quiet -p build/dev
}

check_wayland() {
    need kwin_wayland dbus-run-session
    ensure_build
    tests/integration/kwin-startup.sh build/dev/desktop/nexus-shell/nexus-shell
}

check_glass() {
    need kwin_wayland dbus-run-session
    ensure_build
    tests/integration/glass-rendering.sh build/dev/tests/integration/tst_glassrendering
}

# Each test has its own session, so two can run at once.
check_session() {
    need kwin_wayland dbus-run-session Xvfb xdotool import foot
    ensure_build
    printf 'tests/integration/%s.sh\0' smoke apps background panel dock launcher notifications |
        xargs -0 -n 1 -P 2 tests/integration/session.sh
}

# run_cargo ARGUMENT...: in the workspace of the services.
run_cargo() {
    need cargo rustc cc pkg-config
    export CARGO_HOME="${CARGO_HOME:-$REPO_ROOT/build/cargo-home}"
    export CARGO_TARGET_DIR="${CARGO_TARGET_DIR:-$REPO_ROOT/build/cargo}"
    (cd system && cargo "$@")
}

check_rust-format() { need rustfmt && run_cargo fmt --all -- --check; }
check_rust-lint() { need cargo-clippy && run_cargo clippy --workspace --all-targets --locked -- -D warnings; }
check_rust-tests() {
    need dbus-daemon flatpak gpg python3
    run_cargo test --workspace --locked
}

log_dir="$REPO_ROOT/build/validation"
mkdir -p -- "$log_dir"
failed=0
tools_missing=0
for name in "${selected[@]}"; do
    [[ " ${skipped[*]} " != *" $name "* ]] || continue
    log="$log_dir/$name.log"
    # A separate shell keeps errexit active inside the check.
    set +e
    (
        set -e
        "check_$name"
    ) >"$log" 2>&1
    status=$?
    set -e
    case "$status" in
    0) printf 'PASS  %s\n' "$name" ;;
    "$EXIT_MISSING")
        if [[ "$allow_missing" == 1 ]]; then
            printf 'SKIP  %s (%s)\n' "$name" "$(grep -m 1 -i missing "$log")"
        else
            printf 'MISS  %s (%s)\n' "$name" "$(grep -m 1 -i missing "$log")"
            tools_missing=1
        fi
        ;;
    *)
        printf 'FAIL  %s, last lines of %s:\n' "$name" "${log#"$REPO_ROOT"/}"
        tail -n 40 -- "$log" | sed 's/^/      /'
        failed=1
        ;;
    esac
done

[[ "$failed" == 0 ]] || exit "$EXIT_FAILURE"
[[ "$tools_missing" == 0 ]] || exit "$EXIT_MISSING"
