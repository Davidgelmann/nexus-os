#!/usr/bin/env bash
# Installs NEXUS OS in virtual machines with the real graphical installer and
# checks that the installed systems start.
#
# Usage: tests/system/installer/run.sh [OPTION]... [SCENARIO]...
#
#   --deb FILE    package to test in a small test image, may be repeated for
#                 nexus-installer and the patched calamares packages
#   --iso FILE    test this NEXUS live image instead
#   --work DIR    caches and results, default build/installer-tests
#   --jobs N      virtual machines at the same time, default 2
#   --boot-only   only start the disks of the last run again
#   --list        list the scenarios
#   --dry-run     print the commands without running them
#   -h, --help    show this help
#
# Without a scenario, all of them run. Without --deb and --iso, the package is
# built from installer/. Needs Docker or Podman, network access for the first
# run and 20 GB of free space. Uses KVM if /dev/kvm is available. Without it one
# scenario takes about half an hour.
#
# Virtual machines only get image files that this test creates below DIR. The
# container has no access to disks of this machine.
#
# Exit codes: 0 all passed, 1 a scenario failed, 2 usage, 3 no container engine,
# 5 not enough disk space.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/../../../tools/lib/common.sh"

readonly ALL=(uefi-erase bios-erase uefi-encrypted dual-boot cancel-before-confirm)
work="$REPO_ROOT/build/installer-tests"
debs=()
iso=''
jobs=2
test_args=()
scenarios=()
boot_only=0
while [[ $# -gt 0 ]]; do
    case "$1" in
    --deb) debs+=("$(option_value "$@")") && shift 2 ;;
    --iso) iso="$(option_value "$@")" && shift 2 ;;
    --work) work="$(option_value "$@")" && shift 2 ;;
    --jobs) jobs="$(option_value "$@")" && shift 2 ;;
    --boot-only) boot_only=1 && shift ;;
    --list) printf '%s\n' "${ALL[@]}" && exit 0 ;;
    --dry-run) DRY_RUN=1 && shift ;;
    -h | --help) print_help "$0" && exit 0 ;;
    -*) die "$EXIT_USAGE" "Unknown option: $1" ;;
    *)
        [[ " ${ALL[*]} " == *" $1 "* ]] || die "$EXIT_USAGE" "Unknown scenario: $1"
        scenarios+=("$1") && shift
        ;;
    esac
done
[[ ${#scenarios[@]} -gt 0 ]] || scenarios=("${ALL[@]}")
[[ "$jobs" =~ ^[1-9][0-9]*$ ]] || die "$EXIT_USAGE" "--jobs needs a number"
[[ ${#debs[@]} -eq 0 || -z "$iso" ]] || die "$EXIT_USAGE" "Use either --deb or --iso"
for file in "${debs[@]}" "$iso"; do
    [[ -z "$file" || -f "$file" ]] || die "$EXIT_USAGE" "Not a file: $file"
done
work="$(realpath -m -- "$work")"
[[ "$work" != /dev && "$work" != /dev/* ]] || die "$EXIT_USAGE" "--work must be a folder for image files"

if command -v docker >/dev/null; then
    engine=docker
elif command -v podman >/dev/null; then
    engine=podman
else
    die "$EXIT_MISSING" "Install Docker or Podman to run the installer tests."
fi
require_disk_space "$work" 20480

read -r -a shared_args <<<"${NEXUS_CONTAINER_ARGS:-}"
read -r -a run_args <<<"${NEXUS_CONTAINER_RUN_ARGS:-}"
cd -- "$REPO_ROOT"
image=nexus-installer-vm:dev
run "$engine" build -q "${shared_args[@]}" -t "$image" -f tests/system/installer/Containerfile .
run mkdir -p -- "$work"
# The sources are read-only for the tests.
mounts=(--rm -v "$REPO_ROOT:/workspace:ro" -v "$work:/work")

if [[ "$boot_only" == 1 ]]; then
    test_args+=(--boot-only)
else
    media=(--work /work)
    if [[ -n "$iso" ]]; then
        mounts+=(-v "$(realpath -- "$iso"):/media-under-test.iso:ro")
        media+=(--iso /media-under-test.iso)
    else
        if [[ ${#debs[@]} -eq 0 ]]; then
            # An older package must not be tested by mistake.
            run rm -rf -- "$work/package"
            run installer/build-package.sh --output "$work/package"
            debs=("$work"/package/nexus-installer_*.deb)
        fi
        for deb in "${debs[@]}"; do
            mounts+=(-v "$(realpath -m -- "$deb"):/packages-under-test/${deb##*/}:ro")
            media+=(--deb "/packages-under-test/${deb##*/}")
        done
    fi
    # mmdebstrap mounts /proc inside the systems that it builds.
    run "$engine" run "${mounts[@]}" "${shared_args[@]}" "${run_args[@]}" \
        --cap-add SYS_ADMIN --security-opt apparmor=unconfined \
        "$image" tests/system/installer/build-media.sh "${media[@]}"
fi

[[ ! -e /dev/kvm ]] || mounts+=(--device /dev/kvm)
live=/work/live.iso
[[ -z "$iso" ]] || live=/media-under-test.iso
run "$engine" run "${mounts[@]}" --network none "$image" \
    python3 tests/system/installer/vmtest.py --work /work --iso "$live" --jobs "$jobs" \
    "${test_args[@]}" "${scenarios[@]}"
