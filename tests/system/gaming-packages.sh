#!/usr/bin/env bash
# Installs what the Gaming page installs in one click, in a clean Ubuntu with
# the APT sources of NEXUS OS, and uses it as a normal user.
#
# Usage: tests/system/gaming-packages.sh [--keep]
#
#   --keep      do not delete the container after the test
#   -h, --help  show this help
#
# Runs on the host, not in the development container. It starts a throw-away
# container with systemd, without a graphics card: Vulkan draws with the
# processor. It downloads about 1 GB from the Ubuntu archive.
#
# Steam downloads its client from Valve at the first start. Where that server
# cannot be reached, the test reports this one check as SKIP and still ends
# with 0. NVIDIA's drivers are only simulated.
#
# Environment:
#   NEXUS_CONTAINER_RUN_ARGS  extra arguments for "docker run", split on spaces
#
# Exit codes: 0 success, 1 failed, 2 usage, 3 no container engine.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/../../tools/lib/common.sh"

keep=0
while [[ $# -gt 0 ]]; do
    case "$1" in
    --keep) keep=1 && shift ;;
    -h | --help) print_help "$0" && exit 0 ;;
    *) die "$EXIT_USAGE" "Unknown option: $1" ;;
    esac
done

if command -v docker >/dev/null; then
    engine=docker
elif command -v podman >/dev/null; then
    engine=podman
else
    die "$EXIT_MISSING" "Install Docker or Podman to run this test."
fi

container="nexus-gaming-test-$$"
finish() {
    if [[ "$keep" == 1 ]]; then
        log_info "Kept the container $container. Delete it with: $engine rm -f $container"
    else
        "$engine" rm -f "$container" >/dev/null 2>&1 || true
    fi
}
trap finish EXIT

# systemd needs control groups that it can write to, in its own namespace.
# shellcheck disable=SC2016 # expanded in the container
start='umount -R /sys/fs/cgroup && mount -t cgroup2 cgroup2 /sys/fs/cgroup && exec /usr/lib/systemd/systemd'
read -r -a extra <<<"${NEXUS_CONTAINER_RUN_ARGS:-}"
guest=/workspace/tests/system/gaming-packages-guest.sh
log_info "Preparing a new container."
"$engine" run -d --name "$container" --cgroupns private --tmpfs /run --tmpfs /run/lock \
    --cap-add SYS_ADMIN --security-opt seccomp=unconfined --security-opt apparmor=unconfined \
    -e container=docker -e LANG=C.UTF-8 -v "$REPO_ROOT:/workspace:ro" "${extra[@]}" \
    ubuntu:26.04 sh -c "$guest prepare && $start" >/dev/null

# The container ends by itself if the preparation fails.
until "$engine" exec "$container" test -S /run/systemd/private 2>/dev/null; do
    if [[ "$("$engine" inspect -f '{{.State.Running}}' "$container")" != true ]]; then
        "$engine" logs --tail 60 "$container" >&2
        die "$EXIT_FAILURE" "The container did not start."
    fi
    sleep 1
done
"$engine" exec "$container" systemctl is-system-running --wait >/dev/null || true
"$engine" exec "$container" "$guest" test || die "$EXIT_FAILURE" "The test failed."
log_info "No check failed."
