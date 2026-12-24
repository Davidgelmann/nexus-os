#!/usr/bin/env bash
# Runs the project's automated checks and prints one result line for each.
#
# Usage: tools/validate-build.sh [--only NAME]... [--allow-missing] [--list]
#
#   --only NAME      run this check, may be repeated
#   --allow-missing  report checks with missing tools as skipped, not failed
#   --list           list the check names
#   -h, --help       show this help
#
# Checks that need a build use build/dev and bring it up to date first. Nothing
# outside build/ is written.
#
# Exit codes: 0 all passed, 1 a check failed, 2 usage, 3 a tool is missing.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/lib/common.sh"

readonly ALL_CHECKS=(structure shell-lint shell-format cpp-format qml-format desktop-entry scripts build qml-lint cpp-lint wayland glass session)

selected=()
allow_missing=0
while [[ $# -gt 0 ]]; do
    case "$1" in
    --only)
        name="$(option_value "$@")"
        [[ " ${ALL_CHECKS[*]} " == *" $name "* ]] || die "$EXIT_USAGE" "Unknown check: $name"
        selected+=("$name")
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

find_files() {
    find desktop system apps installer iso tests tools -type f "$@" -not -path '*/output/*' -print0
}
mapfile -d '' -t shell_files < <(find_files -name '*.sh')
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
    find_files -name '*.desktop' | xargs -0 -r desktop-file-validate
}

check_scripts() { need bats && bats tests/unit/tools; }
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
    printf 'tests/integration/%s.sh\0' smoke background panel dock launcher notifications |
        xargs -0 -n 1 -P 2 tests/integration/session.sh
}

log_dir="$REPO_ROOT/build/validation"
mkdir -p -- "$log_dir"
failed=0
tools_missing=0
for name in "${selected[@]}"; do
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
