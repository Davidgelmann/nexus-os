#!/usr/bin/env bash
# Builds the rootfs stage twice, each time on a differently configured "host",
# and passes only if both archives are byte-identical and contain nothing from
# either host. Needs network access and root; run it through:
#   tools/container.sh --iso tests/iso/reproducible-rootfs.sh
#
# The builds differ in host name, /etc/hostname, /etc/resolv.conf, /etc/hosts,
# umask, time zone, locale, home, proxy exceptions, TMPDIR and output path.
# They share the kernel, clock, CPU and container image.
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"

work_dir="$(mktemp -d)"
trap 'rm -rf -- "$work_dir"' EXIT
# APT downloads as the user _apt, which must be able to reach TMPDIR.
chmod 755 "$work_dir"

# Unlikely to occur in a package, so finding it means that host state leaked.
marker=nexus-leak-marker

# build_on_host HOST UMASK TIMEZONE LOCALE OUTPUT: builds in own UTS and mount
# namespaces, so the changes are invisible outside.
build_on_host() {
    local host="$marker-$1" fake="$work_dir/etc-$1" file
    mkdir -- "$fake" "$work_dir/tmp-$1"
    echo "$host" >"$fake/hostname"
    # The real entries must stay, or downloads could not resolve names.
    for file in resolv.conf hosts; do
        { echo "# $host" && cat -- "/etc/$file"; } >"$fake/$file"
    done
    # shellcheck disable=SC2016 # expanded by the inner shell
    env TZ="$3" LANG="$4" LC_ALL="$4" HOME="/$host" NEXUS_TEST_HOST="$host" \
        TMPDIR="$work_dir/tmp-$1" no_proxy="${no_proxy:-localhost},$host.invalid" \
        unshare --uts --mount bash -euc '
            hostname "$1"
            for file in hostname resolv.conf hosts; do
                mount --bind "$2/$file" "/etc/$file"
            done
            umask "$3"
            exec "$4" --output "$5"
        ' bash "$host" "$fake" "$2" "$root/iso/build.sh" "$5"
}

first="$work_dir/first"
# Also proves that the output path is never run as shell code.
second="$work_dir/second \"it's\" \$(touch injected) \`touch injected\`"

pids=()
build_on_host first 022 UTC C.UTF-8 "$first" >"$work_dir/first.log" 2>&1 &
pids+=("$!")
build_on_host second 077 NXT-14 de_DE.UTF-8 "$second" >"$work_dir/second.log" 2>&1 &
pids+=("$!")
for pid in "${pids[@]}"; do
    wait "$pid" || {
        tail -n 30 -- "$work_dir"/*.log >&2
        echo "a rootfs build failed" >&2
        exit 1
    }
done

failed=0
problem() {
    echo "FAIL: $*" >&2
    failed=1
}

archives=("$first"/*-rootfs.tar)
archive="${archives[0]}"
second_archive="$second/$(basename -- "$archive")"

for file in "$first"/*; do
    cmp -- "$file" "$second/$(basename -- "$file")" ||
        problem "the builds differ in $(basename -- "$file")"
done

for tar_file in "$archive" "$second_archive"; do
    tar -tf "$tar_file" >"$work_dir/names"
    for name in ./etc/hostname ./etc/resolv.conf; do
        if grep -qxF -- "$name" "$work_dir/names"; then
            problem "$name is in the image: $(tar -xOf "$tar_file" "$name" | head -n 1)"
        fi
    done
    [[ -z "$(tar -xOf "$tar_file" ./etc/machine-id)" ]] ||
        problem "/etc/machine-id is not empty"
    # Names, link targets and file contents, all uncompressed in the archive.
    # The work directory covers TMPDIR and the output path.
    for value in "$marker" "$work_dir"; do
        if grep -qaF -- "$value" "$tar_file"; then
            problem "the image contains the build host's value $value"
        fi
    done
done

if [[ "$failed" == 1 ]]; then
    # Shows which files differ; GNU tar compares content, mode and time.
    mkdir -- "$work_dir/unpacked"
    tar -xf "$archive" -C "$work_dir/unpacked" --exclude='./dev/*'
    tar -df "$second_archive" -C "$work_dir/unpacked" --exclude='./dev/*' 2>&1 | head -n 40 >&2 || true
    exit 1
fi
cat -- "$first"/*.sha256
echo "both builds are identical and free of host state"
