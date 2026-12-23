#!/usr/bin/env bash
# Builds NEXUS OS image stages from a pinned Ubuntu archive snapshot.
#
# Usage: iso/build.sh [--stage NAME] [--output DIR] [--check] [--dry-run]
#
# Stages:
#   rootfs  base root filesystem as a reproducible tar archive (default)
#   image   bootable ISO. NOT IMPLEMENTED, planned for Phase 2.
#
#   --output DIR  where to write results, default iso/output
#   --check       check the requirements only
#   --dry-run     check the requirements and print the build command
#   -h, --help    show this help
#
# Only files below the output directory are written. No disk or partition is
# touched. Run it through: tools/container.sh --iso iso/build.sh
#
# Exit codes: 0 success, 1 build failed, 2 usage, 3 missing command,
# 4 unsupported platform, 5 not enough disk space, 6 stage not implemented.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/../tools/lib/common.sh"
# shellcheck source=iso/config/release.conf
source "$REPO_ROOT/iso/config/release.conf"

stage=rootfs
output="$REPO_ROOT/iso/output"
check_only=0

while [[ $# -gt 0 ]]; do
    case "$1" in
    --stage)
        stage="$(option_value "$@")"
        shift 2
        ;;
    --output)
        output="$(option_value "$@")"
        shift 2
        ;;
    --check) check_only=1 && shift ;;
    --dry-run) DRY_RUN=1 && shift ;;
    -h | --help) print_help "$0" && exit 0 ;;
    *) die "$EXIT_USAGE" "Unknown option: $1" ;;
    esac
done

case "$stage" in
rootfs) ;;
image) die "$EXIT_NOT_IMPLEMENTED" "The bootable image is planned for Phase 2. See docs/ROADMAP.md." ;;
*) die "$EXIT_USAGE" "Unknown stage: $stage" ;;
esac

require_supported_platform
require_commands mmdebstrap sha256sum
# An absolute path can never look like an option to the commands below.
output="$(realpath -m -- "$output")"
require_disk_space "$output" 2048
if [[ "$check_only" == 1 ]]; then
    log_info "This machine can build the $stage stage."
    exit 0
fi
[[ "$DRY_RUN" == 1 || "$EUID" -eq 0 ]] ||
    die "$EXIT_USAGE" "The rootfs stage must run as root. Use: tools/container.sh --iso iso/build.sh"

# The same inputs must give the same files on every machine, so nothing of the
# caller's environment reaches the package scripts, apart from what is needed to
# download (proxies) and to find scratch space (TMPDIR). The variables stay
# usable in this script. The fixed umask is a precaution for the image and keeps
# the result files readable.
while read -r variable; do
    case "${variable,,}" in
    http_proxy | https_proxy | all_proxy | no_proxy | tmpdir) ;;
    *) export -n "${variable?}" ;;
    esac
done < <(compgen -e)
export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
export HOME=/root LC_ALL=C.UTF-8 TZ=UTC
umask 022

# File times in the result are capped at the snapshot time.
SOURCE_DATE_EPOCH="$(date -u -d "${SNAPSHOT:0:8} ${SNAPSHOT:9:2}:${SNAPSHOT:11:2}:${SNAPSHOT:13:2}" +%s)"
export SOURCE_DATE_EPOCH

mirror="https://snapshot.ubuntu.com/ubuntu/$SNAPSHOT"
packages="$(read_list "$REPO_ROOT/iso/config/packages-base.txt" | paste -sd,)"
name="nexus-os-$(<"$REPO_ROOT/VERSION")-$ARCHITECTURE-rootfs"

sources=()
for suite in "$UBUNTU_CODENAME" "$UBUNTU_CODENAME-updates" "$UBUNTU_CODENAME-security"; do
    sources+=("deb [signed-by=/usr/share/keyrings/ubuntu-archive-keyring.gpg] $mirror $suite ${COMPONENTS//,/ }")
done

run mkdir -p -- "$output"
# Finished files replace old ones only after the whole build succeeded.
partial="$output/.partial"
run rm -rf -- "$partial"
run mkdir -- "$partial"

# mmdebstrap runs these hooks with "sh -c" and the root filesystem as $1. The
# manifest path goes through the environment, because a path pasted into the
# shell code could break it or run commands.
export NEXUS_MANIFEST="$partial/$name.manifest"
# shellcheck disable=SC2016 # expanded by the hook's shell
manifest_hook='chroot "$1" dpkg-query -W >"$NEXUS_MANIFEST"'
# mmdebstrap copies these two files from the build host, for network access
# during the build. They would leak the builder's name and DNS servers and make
# every machine produce another archive. Both stay absent: the installer or live
# session names the machine, and the network service that Phase 2 adds writes
# resolv.conf. mmdebstrap itself empties /etc/machine-id, so that systemd
# creates a new one on first boot.
# shellcheck disable=SC2016 # expanded by the hook's shell
host_files_hook='rm -f -- "$1/etc/hostname" "$1/etc/resolv.conf"'

log_info "Building $name from the $SNAPSHOT snapshot"
run mmdebstrap \
    --mode=root \
    --variant=minbase \
    --architectures="$ARCHITECTURE" \
    --include="$packages" \
    --customize-hook="$manifest_hook" \
    --customize-hook="$host_files_hook" \
    "$UBUNTU_CODENAME" "$partial/$name.tar" "${sources[@]}" ||
    die "$EXIT_FAILURE" "mmdebstrap failed. Partial files are in $partial."

if [[ "$DRY_RUN" == 1 ]]; then
    exit 0
fi

(cd -- "$partial" && sha256sum -- "$name.tar" "$name.manifest" >"$name.sha256")
mv -f -- "$partial/$name".* "$output/"
rmdir -- "$partial"
log_info "Wrote $output/$name.tar"
cat -- "$output/$name.sha256"
