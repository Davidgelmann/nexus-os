#!/usr/bin/env bash
# Builds the rootfs stage twice and passes only if both archives are
# byte-identical. Needs network access; run it through:
#   tools/container.sh --iso tests/iso/reproducible-rootfs.sh
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"

work_dir="$(mktemp -d)"
trap 'rm -rf -- "$work_dir"' EXIT

pids=()
for attempt in first second; do
    "$root/iso/build.sh" --output "$work_dir/$attempt" >"$work_dir/$attempt.log" 2>&1 &
    pids+=("$!")
done
for pid in "${pids[@]}"; do
    wait "$pid" || {
        tail -n 30 -- "$work_dir"/*.log >&2
        echo "a rootfs build failed" >&2
        exit 1
    }
done

for file in "$work_dir"/first/*; do
    cmp -- "$file" "$work_dir/second/$(basename -- "$file")"
done
cat -- "$work_dir"/first/*.sha256
echo "both builds are identical"
