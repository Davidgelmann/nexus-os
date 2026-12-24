#!/usr/bin/env bash
# Builds NEXUS OS image stages from a pinned Ubuntu archive snapshot.
#
# Usage: iso/build.sh [--stage NAME] [--minimal] [--cache DIR] [--extra DIR]
#                     [--output DIR] [--check] [--dry-run]
#
# Stages:
#   rootfs  base root filesystem as a reproducible tar archive (default)
#   image   bootable live ISO with its package manifest and checksums
#
#   --minimal     image stage only: leave out the desktop and the NEXUS packages.
#                 For quick tests of the boot process
#   --cache DIR   image stage only: keep downloaded packages in DIR and use them
#                 again. APT compares only the size of a file that it finds
#                 there, so nobody else must be able to write to DIR
#   --extra DIR   image stage only: prefer the packages in DIR to those from
#                 Ubuntu when their version is higher. For the Calamares with the
#                 NEXUS patch, from installer/calamares-package/build.sh
#   --output DIR  where to write results, default iso/output
#   --check       check the requirements only
#   --dry-run     check the requirements and print the build command
#   -h, --help    show this help
#
# Only files below the output directory are written. No disk or partition is
# touched. Run it through: tools/container.sh --iso iso/build.sh
#
# Exit codes: 0 success, 1 build failed, 2 usage, 3 missing command,
# 4 unsupported platform, 5 not enough disk space.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/../tools/lib/common.sh"
# shellcheck source=iso/config/release.conf
source "$REPO_ROOT/iso/config/release.conf"

stage=rootfs
output="$REPO_ROOT/iso/output"
check_only=0
minimal=0
cache=''
extra=''

while [[ $# -gt 0 ]]; do
    case "$1" in
    --stage)
        stage="$(option_value "$@")"
        shift 2
        ;;
    --cache)
        cache="$(option_value "$@")"
        shift 2
        ;;
    --extra)
        extra="$(option_value "$@")"
        shift 2
        ;;
    --output)
        output="$(option_value "$@")"
        shift 2
        ;;
    --minimal) minimal=1 && shift ;;
    --check) check_only=1 && shift ;;
    --dry-run) DRY_RUN=1 && shift ;;
    -h | --help) print_help "$0" && exit 0 ;;
    *) die "$EXIT_USAGE" "Unknown option: $1" ;;
    esac
done

commands=(mmdebstrap sha256sum)
case "$stage" in
rootfs)
    [[ "$minimal" == 0 && -z "$cache$extra" ]] ||
        die "$EXIT_USAGE" "--minimal, --cache and --extra need --stage image"
    disk_space=2048
    ;;
image)
    commands+=(mcopy mkfs.vfat mksquashfs xorriso)
    [[ "$minimal" == 1 ]] || commands+=(dpkg-scanpackages)
    disk_space=16384
    [[ -z "$extra" || -d "$extra" ]] || die "$EXIT_USAGE" "Not a folder: $extra"
    [[ -z "$extra" || "$minimal" == 0 ]] || die "$EXIT_USAGE" "--extra does not work with --minimal"
    ;;
*) die "$EXIT_USAGE" "Unknown stage: $stage" ;;
esac

require_supported_platform
require_commands "${commands[@]}"
# An absolute path can never look like an option to the commands below.
output="$(realpath -m -- "$output")"
[[ -z "$cache" ]] || cache="$(realpath -m -- "$cache")"
[[ -z "$extra" ]] || extra="$(realpath -- "$extra")"
require_disk_space "$output" "$disk_space"
[[ "$stage" == rootfs ]] || require_disk_space "${TMPDIR:-/tmp}" "$disk_space"
if [[ "$check_only" == 1 ]]; then
    log_info "This machine can build the $stage stage."
    exit 0
fi
[[ "$DRY_RUN" == 1 || "$EUID" -eq 0 ]] ||
    die "$EXIT_USAGE" "The $stage stage must run as root. Use: tools/container.sh --iso iso/build.sh"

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
lists=("$REPO_ROOT/iso/config/packages-base.txt")
name="nexus-os-$(<"$REPO_ROOT/VERSION")-$ARCHITECTURE"
case "$stage" in
rootfs) name+=-rootfs ;;
image)
    lists+=("$REPO_ROOT/iso/config/packages-live.txt")
    if [[ "$minimal" == 1 ]]; then
        name+=-minimal
    else
        lists+=("$REPO_ROOT/iso/config/packages-desktop.txt")
    fi
    ;;
esac
packages="$(for list in "${lists[@]}"; do read_list "$list"; done | paste -sd,)"

# The snapshot server is slow at times. The lists always come from it, but the
# packages come from Ubuntu's normal archive while it still has them. APT checks
# each one against the lists, so both give the same files.
mirrors="$(mktemp)"
trap 'rm -f -- "$mirrors"' EXIT
printf '%s\t%s\n' "http://archive.ubuntu.com/ubuntu" "type:deb priority:1" \
    "$mirror" "priority:2" >"$mirrors"
# APT reads the file as the user _apt.
chmod 644 -- "$mirrors"

log_info "Package lists: $mirror"
sources=()
for suite in "$UBUNTU_CODENAME" "$UBUNTU_CODENAME-updates" "$UBUNTU_CODENAME-security"; do
    sources+=("deb [signed-by=/usr/share/keyrings/ubuntu-archive-keyring.gpg] mirror+file:$mirrors $suite ${COMPONENTS//,/ }")
done

# publish FILE...: adds checksums and moves the results out of $partial.
publish() {
    (cd -- "$partial" && sha256sum -- "$@" >"$name.sha256")
    mv -f -- "$partial/$name".* "$output/"
    rmdir -- "$partial"
    log_info "Wrote $output/$1"
    cat -- "$output/$name.sha256"
}

run mkdir -p -- "$output"
# Finished files replace old ones only after the whole build succeeded.
partial="$output/.partial"
run rm -rf -- "$partial"
run mkdir -- "$partial"

if [[ "$stage" == image ]]; then
    # Outside the output directory, because its path goes into an APT source,
    # which cannot hold every character.
    work='<temporary folder>'
    if [[ "$DRY_RUN" != 1 ]]; then
        work="$(mktemp -d)"
        trap 'rm -rf -- "$work" "$mirrors"' EXIT
        # APT reads the package repository as the user _apt.
        chmod 755 -- "$work"
    fi
    export NEXUS_ISO_TREE="$work/tree"
    run mkdir -- "$work/tree"

    if [[ "$minimal" == 0 ]]; then
        log_info "Building the NEXUS packages"
        run "$REPO_ROOT/distribution/build-packages.sh" --output "$work/repository"
        run env CARGO_HOME="${cache:-$work}/cargo-home" CARGO_TARGET_DIR="$work/cargo" \
            "$REPO_ROOT/system/build-package.sh" --output "$work/repository"
        run rm -rf -- "$work/cargo"
        run "$REPO_ROOT/installer/build-package.sh" --output "$work/repository"
        if [[ -n "$extra" ]]; then
            run cp -- "$extra"/*.deb "$work/repository/"
        else
            log_warn "Using Ubuntu's Calamares, which can crash on the encryption page. See --extra."
        fi
        if [[ "$DRY_RUN" != 1 ]]; then
            (cd -- "$work/repository" && dpkg-scanpackages --multiversion . >Packages)
        fi
        sources+=("deb [trusted=yes] copy:$work/repository ./")
    fi

    hooks=(--customize-hook="$REPO_ROOT/iso/hooks/live-system.sh")
    if [[ -n "$cache" ]]; then
        # mmdebstrap runs a hook with arguments through "sh -c", so the paths go
        # through the environment.
        export NEXUS_PACKAGE_CACHE="$cache" NEXUS_CACHE_HOOK="$REPO_ROOT/iso/hooks/package-cache.sh"
        # shellcheck disable=SC2016 # expanded by the hook's shell
        hooks=(
            --skip=download/empty
            --setup-hook='"$NEXUS_CACHE_HOOK" load "$1"'
            --customize-hook='"$NEXUS_CACHE_HOOK" save "$1"'
            "${hooks[@]}"
        )
    fi

    log_info "Building $name from the $SNAPSHOT snapshot"
    run mmdebstrap \
        --mode=root \
        --variant=minbase \
        --architectures="$ARCHITECTURE" \
        --include="$packages" \
        "${hooks[@]}" \
        "$UBUNTU_CODENAME" "$work/rootfs.tar" "${sources[@]}" ||
        die "$EXIT_FAILURE" "mmdebstrap failed"
    run "$REPO_ROOT/iso/scripts/assemble-iso.sh" "$work" "$partial/$name.iso"
    [[ "$DRY_RUN" != 1 ]] || exit 0

    install -m 644 -- "$work/tree/casper/filesystem.manifest" "$partial/$name.manifest"
    publish "$name.iso" "$name.manifest"
    exit 0
fi

# mmdebstrap runs these hooks with "sh -c" and the root filesystem as $1. The
# manifest path goes through the environment, because a path pasted into the
# shell code could break it or run commands.
export NEXUS_MANIFEST="$partial/$name.manifest"
# shellcheck disable=SC2016 # expanded by the hook's shell
manifest_hook='chroot "$1" dpkg-query -W >"$NEXUS_MANIFEST"'
# mmdebstrap copies these two files from the build host, for network access
# during the build. They would leak the builder's name and DNS servers and make
# every machine produce another archive. Both stay absent: the installer or live
# session names the machine, and the live image links
# resolv.conf to systemd-resolved. mmdebstrap itself empties /etc/machine-id, so that systemd
# creates a new one on first boot.
# shellcheck disable=SC2016 # expanded by the hook's shell
host_files_hook='rm -f -- "$1/etc/hostname" "$1/etc/resolv.conf"'

# The archive's name is that of the snapshot, not of the temporary list.
export NEXUS_MIRROR="$mirror"
# shellcheck disable=SC2016 # expanded by the hook's shell
sources_hook='sed -i "s|mirror+file:[^ ]*|$NEXUS_MIRROR|" "$1/etc/apt/sources.list"'

log_info "Building $name from the $SNAPSHOT snapshot"
run mmdebstrap \
    --mode=root \
    --variant=minbase \
    --architectures="$ARCHITECTURE" \
    --include="$packages" \
    --customize-hook="$manifest_hook" \
    --customize-hook="$host_files_hook" \
    --customize-hook="$sources_hook" \
    "$UBUNTU_CODENAME" "$partial/$name.tar" "${sources[@]}" ||
    die "$EXIT_FAILURE" "mmdebstrap failed. Partial files are in $partial."

if [[ "$DRY_RUN" == 1 ]]; then
    exit 0
fi

publish "$name.tar" "$name.manifest"
