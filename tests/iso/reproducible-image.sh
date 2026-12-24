#!/usr/bin/env bash
# Builds the bootable image twice, each time on a differently configured
# "host", and passes only if both are byte-identical, contain nothing from
# either host and have the expected boot records. It starts no virtual machine.
#
# Usage: tests/iso/reproducible-image.sh [--minimal] [--cache DIR]
#
# The options are those of iso/build.sh. Needs network access, root, about
# 25 GiB of disk space and, for the desktop image, up to an hour. Run it with:
#   tools/container.sh --iso tests/iso/reproducible-image.sh
#
# The hosts differ as in reproducible-rootfs.sh, and in the number of CPU cores,
# because parallel compression could depend on it.
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"

work_dir="$(mktemp -d)"
trap 'rm -rf -- "$work_dir"' EXIT
# APT downloads as the user _apt, which must be able to reach TMPDIR.
chmod 755 "$work_dir"

# shellcheck source=tests/iso/two-hosts.sh
source "$root/tests/iso/two-hosts.sh"

first="$work_dir/first"
# Also proves that the output path is never run as shell code.
second="$work_dir/second \"it's\" \$(touch injected) \`touch injected\`"

# One after the other, because both together need too much disk and memory.
run_build() {
    local name="$1"
    "${@:2}" >"$work_dir/$name.log" 2>&1 &
    wait "$!" || {
        tail -n 30 -- "$work_dir/$name.log" >&2
        echo "the $name image build failed" >&2
        exit 1
    }
}
run_build first build_on_host first 022 UTC C.UTF-8 "$first" --stage image "$@"
if [[ "$(nproc)" -gt 1 ]]; then
    taskset -cp "0-$(($(nproc) / 2 - 1))" "$$" >/dev/null
fi
run_build second build_on_host second 077 NXT-14 de_DE.UTF-8 "$second" --stage image "$@"

images=("$first"/*.iso)
image="${images[0]}"
for file in "$first"/*; do
    cmp -- "$file" "$second/$(basename -- "$file")" ||
        problem "the builds differ in $(basename -- "$file")"
done

# unpack IMAGE FOLDER: the files of the ISO, and of the live system in it.
unpack() {
    mkdir -- "$2"
    xorriso -osirrox on -indev "$1" -extract / "$2/iso" >/dev/null 2>&1
    unsquashfs -no-progress -d "$2/system" "$2/iso/casper/filesystem.squashfs" >/dev/null
}
unpack "$image" "$work_dir/unpacked"
system="$work_dir/unpacked/system"

if [[ "$failed" == 1 ]]; then
    unpack "$second/$(basename -- "$image")" "$work_dir/other"
    diff -rq --no-dereference "$work_dir/unpacked" "$work_dir/other" 2>&1 | head -n 40 >&2 || true
    exit 1
fi

# The same bytes on both hosts could still contain what the hosts have in common.
[[ ! -e "$system/etc/hostname" ]] || problem "/etc/hostname is in the image"
[[ "$(readlink "$system/etc/resolv.conf")" == ../run/systemd/resolve/stub-resolv.conf ]] ||
    problem "/etc/resolv.conf does not point to systemd-resolved"
[[ -f "$system/etc/machine-id" && ! -s "$system/etc/machine-id" ]] ||
    problem "/etc/machine-id is not empty"
# Its content depends on when it was made, so two builds can be equal by chance.
[[ -z "$(find "$system/var/cache/swcatalog" -type f 2>/dev/null)" ]] ||
    problem "the software catalogue cache is in the image"
# The path covers TMPDIR and the output folder.
for value in "$marker" "$work_dir"; do
    if grep -rqaF -- "$value" "$work_dir/unpacked"; then
        problem "the image contains the build host's value $value"
    fi
done
[[ "$(<"$system/var/lib/dpkg/arch")" == $'amd64\ni386' ]] || problem "i386 is not enabled"
# The manifest names the architecture only of packages that can have several.
if grep -q ':i386' "$work_dir/unpacked/iso/casper/filesystem.manifest" ||
    grep -qx 'Architecture: i386' "$system/var/lib/dpkg/status"; then
    problem "the image contains i386 packages"
fi
if grep -rqE 'snapshot\.ubuntu\.com|trusted=yes' "$system/etc/apt"; then
    problem "the image still uses the APT sources of the build"
fi
keys="$(grep -rlE 'BEGIN ([A-Z]+ )?PRIVATE KEY' "$system/etc" "$system/var" || true)"
[[ -z "$keys" ]] || problem "the image contains private keys: $keys"
[[ "$(stat -c %a:%u:%g "$system")" == 755:0:0 ]] || problem "wrong owner or mode of the root folder"

boot_records="$(xorriso -indev "$image" -report_el_torito plain -report_system_area plain -pvd_info 2>/dev/null)"
for pattern in \
    '^Volume Id +: NEXUS_OS$' \
    '^El Torito boot img : +1  BIOS  y ' \
    '^El Torito boot img : +2  UEFI  y ' \
    '^System area summary: MBR protective-msdos-label grub2-mbr .*GPT' \
    '^GPT type GUID +: +2  28732ac11ff8d211ba4b00a0c93ec93b'; do
    grep -qE -- "$pattern" <<<"$boot_records" || problem "missing boot record: $pattern"
done
(cd -- "$work_dir/unpacked/iso" && md5sum --quiet -c md5sum.txt) || problem "md5sum.txt does not match"

[[ "$failed" == 0 ]] || exit 1
cat -- "$first"/*.sha256
echo "both images are identical, free of host state and have all boot records"
