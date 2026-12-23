#!/usr/bin/env bash
# Configures, builds and tests the Qt 6/QML desktop code.
#
# Usage: tools/build-desktop.sh [--preset NAME] [--no-tests] [--clean] [--dry-run]
#
#   --preset NAME  dev (default) or release
#   --no-tests     build only
#   --clean        remove build/NAME first
#   --dry-run      print the commands without running them
#   -h, --help     show this help
#
# Exit codes: 0 success, 1 build or tests failed, 2 usage, 3 missing command,
# 5 not enough disk space.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/lib/common.sh"

preset=dev
run_tests=1
clean=0

while [[ $# -gt 0 ]]; do
    case "$1" in
    --preset)
        preset="$(option_value "$@")"
        [[ "$preset" == dev || "$preset" == release ]] || die "$EXIT_USAGE" "Unknown preset: $preset"
        shift 2
        ;;
    --no-tests) run_tests=0 && shift ;;
    --clean) clean=1 && shift ;;
    --dry-run) DRY_RUN=1 && shift ;;
    -h | --help) print_help "$0" && exit 0 ;;
    *) die "$EXIT_USAGE" "Unknown option: $1" ;;
    esac
done

require_commands cmake ctest ninja c++
cd -- "$REPO_ROOT"
require_disk_space "$REPO_ROOT/build" 1024
is_supported_platform ||
    log_warn "Not Ubuntu $NEXUS_BASE_VERSION on x86_64. Results may differ from the supported platform."

if [[ "$clean" == 1 ]]; then
    run rm -rf -- "$REPO_ROOT/build/$preset"
fi

run cmake --preset "$preset" || die "$EXIT_FAILURE" "CMake configuration failed."
run cmake --build --preset "$preset" || die "$EXIT_FAILURE" "The build failed."
if [[ "$run_tests" == 1 ]]; then
    run ctest --preset "$preset" -j "$(nproc)" || die "$EXIT_FAILURE" "Tests failed."
fi
[[ "$DRY_RUN" == 1 ]] || log_info "Built build/$preset/desktop/nexus-shell/nexus-shell"
