#!/usr/bin/env bash
# Builds and tests the Rust system services.
#
# Usage: tools/build-system.sh [--release] [--no-tests] [--dry-run]
#
#   --release   optimised build
#   --no-tests  build only
#   --dry-run   print the commands without running them
#   -h, --help  show this help
#
# Output is in build/cargo. The first run downloads the crates that
# system/Cargo.lock names from crates.io to build/cargo-home. The environment
# variables CARGO_TARGET_DIR and CARGO_HOME change these folders.
#
# Exit codes: 0 success, 1 build or test failed, 2 usage, 3 a tool is missing.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/lib/common.sh"

tests=1
profile=()
while [[ $# -gt 0 ]]; do
    case "$1" in
    --release) profile=(--release) && shift ;;
    --no-tests) tests=0 && shift ;;
    --dry-run) DRY_RUN=1 && shift ;;
    -h | --help) print_help "$0" && exit 0 ;;
    *) die "$EXIT_USAGE" "Unknown option: $1" ;;
    esac
done

[[ "$DRY_RUN" == 1 ]] || require_commands cargo rustc cc pkg-config
cd -- "$REPO_ROOT/system"
export CARGO_HOME="${CARGO_HOME:-$REPO_ROOT/build/cargo-home}"
export CARGO_TARGET_DIR="${CARGO_TARGET_DIR:-$REPO_ROOT/build/cargo}"

run cargo build --workspace --locked "${profile[@]}" || die "$EXIT_FAILURE" "The build failed."
if [[ "$tests" == 1 ]]; then
    run cargo test --workspace --locked "${profile[@]}" || die "$EXIT_FAILURE" "Tests failed."
fi
