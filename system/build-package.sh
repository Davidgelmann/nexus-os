#!/usr/bin/env bash
# Builds the Debian packages nexus-services and nexus-recovery from system/.
#
# Usage: system/build-package.sh [--output DIR] [--check] [--dry-run]
#
#   --output DIR  where to write the packages, default build/packages
#   --check       check the requirements only
#   --dry-run     check the requirements and print the build commands
#   -h, --help    show this help
#
# The same commit gives the same packages. Needs no root rights and installs
# nothing. The first run downloads the crates that system/Cargo.lock names. Run
# it through: tools/container.sh system/build-package.sh
#
# Exit codes: 0 success, 1 build failed, 2 usage, 3 missing command,
# 4 unsupported platform, 5 not enough disk space.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/../tools/lib/common.sh"
# shellcheck source=iso/config/release.conf
source "$REPO_ROOT/iso/config/release.conf"

output="$REPO_ROOT/build/packages"
check_only=0
while [[ $# -gt 0 ]]; do
    case "$1" in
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

require_supported_platform
require_commands cargo rustc cc pkg-config dpkg-deb dpkg-shlibdeps gzip md5sum sha256sum strip
output="$(realpath -m -- "$output")"
export CARGO_HOME="${CARGO_HOME:-$REPO_ROOT/build/cargo-home}"
export CARGO_TARGET_DIR="${CARGO_TARGET_DIR:-$REPO_ROOT/build/cargo}"
require_disk_space "$output" 20
require_disk_space "$CARGO_TARGET_DIR" 1500

version="$(<"$REPO_ROOT/VERSION")"
[[ "$version" =~ ^[0-9][A-Za-z0-9.+~-]*$ ]] || die "$EXIT_FAILURE" "VERSION is not usable as a package version: $version"
# In Debian versions "-" starts the packaging revision, and "~" sorts a
# development version before its release.
package_version="${version//-/\~}"
if [[ "$check_only" == 1 ]]; then
    log_info "This machine can build nexus-services and nexus-recovery $package_version."
    exit 0
fi

# Everything below must not depend on the machine or the caller.
umask 022
export LC_ALL=C.UTF-8 TZ=UTC
SOURCE_DATE_EPOCH="$(date -u -d "${SNAPSHOT:0:8} ${SNAPSHOT:9:2}:${SNAPSHOT:11:2}:${SNAPSHOT:13:2}" +%s)"
export SOURCE_DATE_EPOCH
unset RUSTFLAGS
# This form keeps paths with spaces in one piece.
separator=$'\x1f'
export CARGO_ENCODED_RUSTFLAGS="--remap-path-prefix=$REPO_ROOT=/usr/src/nexus-os${separator}--remap-path-prefix=$CARGO_HOME=/usr/src/cargo"

cargo_build=(cargo build --manifest-path "$REPO_ROOT/system/Cargo.toml" --release --locked --bin nexus-services --bin nexus-recoveryd)
if [[ "$DRY_RUN" == 1 ]]; then
    run "${cargo_build[@]}"
    for name in nexus-services nexus-recovery; do
        run dpkg-deb --root-owner-group --build '<temporary folder>' "$output/${name}_${package_version}_amd64.deb"
    done
    exit 0
fi
"${cargo_build[@]}" || die "$EXIT_FAILURE" "The build failed."

work="$(mktemp -d)"
trap 'rm -rf -- "$work"' EXIT

# put MODE SOURCE TARGET: SOURCE is relative to the repository or absolute.
put() {
    local source="$2"
    [[ "$source" == /* ]] || source="$REPO_ROOT/$source"
    install -D -m "$1" -- "$source" "$root/$3"
}

# begin NAME: starts an empty package.
begin() {
    package="$1"
    root="$work/$package"
    mkdir -p -- "$root/DEBIAN"
}

# finish PROGRAM: adds what every package has and builds it. PROGRAM is the
# path in the package whose libraries become dependencies.
finish() {
    local program="$1" packaging="$REPO_ROOT/system/packaging/$package" script
    local name="${package}_${package_version}_amd64.deb" libraries installed_size
    strip --strip-unneeded --remove-section=.comment -- "$root/$program"
    put 644 system/packaging/copyright "usr/share/doc/$package/copyright"
    printf '%s\n' "$package ($package_version) unstable; urgency=medium" '' \
        '  * Built from the NEXUS OS repository. Its Git history lists the changes.' '' \
        " -- $(sed -n 's/^Maintainer: //p' "$packaging/control")  $(date -u -R -d "@$SOURCE_DATE_EPOCH")" |
        gzip -9n >"$root/usr/share/doc/$package/changelog.gz"

    # dpkg-shlibdeps wants to be inside a source package.
    mkdir -p -- "$work/source/debian"
    printf '%s\n' "Source: $package" '' "Package: $package" 'Architecture: amd64' >"$work/source/debian/control"
    libraries="$(cd -- "$work/source" && dpkg-shlibdeps -O "$root/$program" 2>"$work/shlibdeps.log")" || {
        cat -- "$work/shlibdeps.log" >&2
        die "$EXIT_FAILURE" "dpkg-shlibdeps failed."
    }
    libraries="${libraries#shlibs:Depends=}"
    [[ -n "$libraries" ]] || die "$EXIT_FAILURE" "$program has no library dependencies."

    installed_size="$(find "$root" -type f -printf '%s\n' | awk '{ total += int(($1 + 1023) / 1024) } END { print total }')"
    sed -e "s/@VERSION@/$package_version/" -e "s/@SIZE@/$installed_size/" -e "s/@SHLIBS@/$libraries/" \
        "$packaging/control" >"$root/DEBIAN/control"
    for script in postinst prerm postrm; do
        install -m 755 -- "$packaging/$script" "$root/DEBIAN/$script"
    done
    [[ ! -f "$packaging/triggers" ]] || install -m 644 -- "$packaging/triggers" "$root/DEBIAN/triggers"
    if [[ -d "$root/etc" ]]; then
        (cd -- "$root" && find etc -type f -printf '/%p\n' | sort >DEBIAN/conffiles)
    fi
    (cd -- "$root" && find . -type f -not -path './DEBIAN/*' -printf '%P\0' | sort -z | xargs -0 md5sum >DEBIAN/md5sums)
    find "$root" -exec touch --no-dereference --date="@$SOURCE_DATE_EPOCH" {} +

    # One thread, because the number of threads can change the compressed file.
    dpkg-deb --root-owner-group --threads-max=1 -Zxz --build "$root" "$work/$name" >/dev/null ||
        die "$EXIT_FAILURE" "dpkg-deb failed."
    mkdir -p -- "$output"
    mv -f -- "$work/$name" "$output/$name"
    log_info "Wrote $output/$name"
    (cd -- "$output" && sha256sum -- "$name")
}

begin nexus-services
data=system/nexus-daemons/data
put 755 "$CARGO_TARGET_DIR/release/nexus-services" usr/libexec/nexus-services/nexus-services
put 644 "$data/nexus-services.service" usr/lib/systemd/user/nexus-services.service
put 644 "$data/io.github.davidgelmann.Nexus1.service" usr/share/dbus-1/services/io.github.davidgelmann.Nexus1.service
put 644 distribution/flatpak/flathub.flatpakrepo usr/share/flatpak/remotes.d/flathub.flatpakrepo
finish usr/libexec/nexus-services/nexus-services

begin nexus-recovery
data=system/nexus-recovery/data
name=io.github.davidgelmann.NexusRecovery1
put 755 "$CARGO_TARGET_DIR/release/nexus-recoveryd" usr/libexec/nexus-recovery/nexus-recoveryd
put 755 "$data/apt-hook" usr/libexec/nexus-recovery/apt-hook
put 644 "$data/$name.service" "usr/share/dbus-1/system-services/$name.service"
put 644 "$data/$name.conf" "usr/share/dbus-1/system.d/$name.conf"
put 644 "$data/$name.policy" "usr/share/polkit-1/actions/$name.policy"
put 644 "$data/nexus-recovery.service" usr/lib/systemd/system/nexus-recovery.service
put 644 "$data/nexus-recovery-update.service" usr/lib/systemd/system/nexus-recovery-update.service
put 755 "$data/initramfs-hook" usr/share/initramfs-tools/hooks/nexus-recovery
put 755 "$data/initramfs-script" usr/share/initramfs-tools/scripts/local-bottom/nexus-recovery
put 644 "$data/80nexus-recovery" etc/apt/apt.conf.d/80nexus-recovery
put 755 "$data/15_nexus-recovery" etc/grub.d/15_nexus-recovery
put 644 "$data/recovery.conf" etc/nexus/recovery.conf
finish usr/libexec/nexus-recovery/nexus-recoveryd
