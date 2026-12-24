#!/usr/bin/env bash
# Runs a command in the Ubuntu 26.04 development container, building the image
# first if its definition changed. Works on any host with Docker or Podman.
# COMMAND runs with your user and group ID, so new files belong to you.
#
# Usage: tools/container.sh [--iso] [--dry-run] [--] COMMAND [ARGUMENT]...
#
#   --iso       run as root with the mount capability that iso/build.sh needs
#   --dry-run   print the commands without running them
#   -h, --help  show this help
#
# Environment:
#   NEXUS_CONTAINER_ARGS  extra arguments for the engine's build and run
#                         commands, split on spaces (for example: --network host)
#   NEXUS_CONTAINER_RUN_ARGS  the same, for the run command only
#
# Exit codes: that of COMMAND, or 2 usage, 3 no container engine.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/lib/common.sh"

iso=0
while [[ $# -gt 0 ]]; do
    case "$1" in
    --iso) iso=1 && shift ;;
    --dry-run) DRY_RUN=1 && shift ;;
    -h | --help) print_help "$0" && exit 0 ;;
    --) shift && break ;;
    -*) die "$EXIT_USAGE" "Unknown option: $1" ;;
    *) break ;;
    esac
done
[[ $# -gt 0 ]] || die "$EXIT_USAGE" "No command given. See --help."

if command -v docker >/dev/null; then
    engine=docker
elif command -v podman >/dev/null; then
    engine=podman
else
    die "$EXIT_MISSING" "Install Docker or Podman to use the development container."
fi

read -r -a shared_args <<<"${NEXUS_CONTAINER_ARGS:-}"
read -r -a extra_run_args <<<"${NEXUS_CONTAINER_RUN_ARGS:-}"

cd -- "$REPO_ROOT"
# The tag follows the definition, so a changed package list gives a new image.
definition="$(cat tools/container/Containerfile tools/packages/{desktop,apps,checks,iso,system}.txt | sha256sum)"
image="nexus-os-dev:${definition:0:12}"
if ! "$engine" image inspect "$image" >/dev/null 2>&1; then
    log_info "Building $image. This downloads about 550 MB once."
    run "$engine" build "${shared_args[@]}" -t "$image" -f tools/container/Containerfile .
fi

run_args=(--rm -v "$REPO_ROOT:/workspace" "${shared_args[@]}" "${extra_run_args[@]}")
if [[ "$iso" == 1 ]]; then
    # mmdebstrap mounts /proc and /sys inside the new root filesystem.
    run_args+=(--cap-add SYS_ADMIN --security-opt apparmor=unconfined)
else
    user_id="$(id -u)"
    group_id="$(id -g)"
    # KWin's binary carries this capability and cannot start without it.
    run_args+=(--cap-add SYS_NICE --user "$user_id:$group_id" -e HOME=/tmp)
    if [[ "$user_id" != 0 ]]; then
        # Programs such as D-Bus refuse to start for a user ID without a name,
        # so the container gets account files that name this one.
        accounts='<temporary folder>'
        if [[ "$DRY_RUN" != 1 ]]; then
            accounts="$(mktemp -d)"
            trap 'rm -rf -- "$accounts"' EXIT
            printf '%s\n' "nexus:x:$user_id:$group_id::/tmp:/bin/bash" \
                'root:x:0:0:root:/root:/bin/bash' \
                'nobody:x:65534:65534:nobody:/nonexistent:/usr/sbin/nologin' >"$accounts/passwd"
            printf '%s\n' "nexus:x:$group_id:" 'root:x:0:' 'nogroup:x:65534:' >"$accounts/group"
            chmod 644 -- "$accounts/passwd" "$accounts/group"
        fi
        run_args+=(-v "$accounts/passwd:/etc/passwd:ro" -v "$accounts/group:/etc/group:ro")
        # Rootless Podman otherwise maps this ID to one that cannot write to
        # the repository. The docker command can be Podman too.
        if [[ "$("$engine" --version)" == *podman* ]]; then
            run_args+=(--userns=keep-id)
        fi
    fi
fi
[[ -t 0 && -t 1 ]] && run_args+=(-it)

run "$engine" run "${run_args[@]}" "$image" "$@"
