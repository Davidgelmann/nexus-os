#!/usr/bin/env bash
# Checks this machine for the NEXUS OS development packages.
#
# Usage: tools/dev-setup.sh [--profile NAME]... [--install [--yes]] [--dry-run]
#
# Without --install, nothing is changed. Profiles are desktop, checks, iso, system, vm
# and all. The default is desktop, checks and system.
#
#   --profile NAME  check this profile, may be repeated
#   --install       install the missing packages with APT
#   --yes           do not ask before installing, for automation
#   --dry-run       print the install commands without running them
#   -h, --help      show this help
#
# Exit codes: 0 all present, 1 install failed, 2 usage, 3 packages missing,
# 4 unsupported platform, 5 not enough disk space.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/lib/common.sh"

readonly INSTALL_DISK_MIB=4096

profiles=()
install=0
assume_yes=0

while [[ $# -gt 0 ]]; do
    case "$1" in
    --profile)
        profile="$(option_value "$@")"
        case "$profile" in
        desktop | checks | iso | system | vm) profiles+=("$profile") ;;
        all) profiles+=(desktop checks iso system vm) ;;
        *) die "$EXIT_USAGE" "Unknown profile: $profile" ;;
        esac
        shift 2
        ;;
    --install) install=1 && shift ;;
    --yes) assume_yes=1 && shift ;;
    --dry-run) DRY_RUN=1 && shift ;;
    -h | --help) print_help "$0" && exit 0 ;;
    *) die "$EXIT_USAGE" "Unknown option: $1" ;;
    esac
done
[[ ${#profiles[@]} -gt 0 ]] || profiles=(desktop checks system)

require_supported_platform
require_commands apt-get dpkg-query

is_installed() {
    [[ "$(dpkg-query -W -f '${db:Status-Status}' "$1" 2>/dev/null)" == installed ]]
}

missing=()
for profile in "${profiles[@]}"; do
    packages="$(read_list "$REPO_ROOT/tools/packages/$profile.txt")"
    while IFS= read -r package; do
        is_installed "$package" || missing+=("$package")
    done <<<"$packages"
done

if [[ ${#missing[@]} -eq 0 ]]; then
    log_info "All packages are present for: ${profiles[*]}"
    exit 0
fi

log_info "Missing packages: ${missing[*]}"
if [[ "$install" == 0 ]]; then
    log_info "Nothing was changed. Add --install to install them."
    exit "$EXIT_MISSING"
fi

require_disk_space /usr "$INSTALL_DISK_MIB"

privilege=()
if [[ "$EUID" -ne 0 ]]; then
    require_commands sudo
    privilege=(sudo)
fi

if [[ "$assume_yes" == 0 && "$DRY_RUN" == 0 ]]; then
    read -r -p "Install these packages with APT? [y/N] " answer
    [[ "$answer" == [yY] ]] || die "$EXIT_MISSING" "Cancelled. Nothing was changed."
fi

run "${privilege[@]}" apt-get update
run "${privilege[@]}" env DEBIAN_FRONTEND=noninteractive \
    apt-get install -y --no-install-recommends "${missing[@]}"
[[ "$DRY_RUN" == 1 ]] || log_info "Installed ${#missing[@]} packages."
