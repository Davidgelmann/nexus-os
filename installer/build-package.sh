#!/usr/bin/env bash
# Builds the Debian package nexus-installer from installer/.
#
# Usage: installer/build-package.sh [--output DIR] [--check] [--dry-run]
#
#   --output DIR  where to write the package, default build/packages
#   --check       check the requirements only
#   --dry-run     check the requirements and print the build command
#   -h, --help    show this help
#
# The same commit gives the same package. Needs no root rights and installs
# nothing. Run it through: tools/container.sh installer/build-package.sh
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
require_commands dpkg-deb gzip md5sum sha256sum
output="$(realpath -m -- "$output")"
require_disk_space "$output" 20

source_dir="$REPO_ROOT/installer"
version="$(<"$REPO_ROOT/VERSION")"
[[ "$version" =~ ^[0-9][A-Za-z0-9.+~-]*$ ]] || die "$EXIT_FAILURE" "VERSION is not usable as a package version: $version"
# In Debian versions "-" starts the packaging revision, and "~" sorts a
# development version before its release.
package_version="${version//-/\~}"
for path in calamares/settings.conf branding/nexus/branding.desc; do
    [[ -f "$source_dir/$path" ]] || die "$EXIT_FAILURE" "Missing installer/$path"
done
if [[ "$check_only" == 1 ]]; then
    log_info "This machine can build nexus-installer $package_version."
    exit 0
fi

name="nexus-installer_${package_version}_all.deb"
if [[ "$DRY_RUN" == 1 ]]; then
    run dpkg-deb --root-owner-group --build '<temporary folder>' "$output/$name"
    exit 0
fi

# Everything below must not depend on the machine or the caller.
umask 022
export LC_ALL=C.UTF-8 TZ=UTC
SOURCE_DATE_EPOCH="$(date -u -d "${SNAPSHOT:0:8} ${SNAPSHOT:9:2}:${SNAPSHOT:11:2}:${SNAPSHOT:13:2}" +%s)"
export SOURCE_DATE_EPOCH

work="$(mktemp -d)"
trap 'rm -rf -- "$work"' EXIT
root="$work/root"

# put MODE SOURCE TARGET
put() { install -D -m "$1" -- "$source_dir/$2" "$root/$3"; }

# put_tree SOURCE TARGET: keeps only the executable bit of each file.
put_tree() {
    local file mode
    while IFS= read -r -d '' file; do
        mode=644
        [[ ! -x "$source_dir/$1/$file" ]] || mode=755
        put "$mode" "$1/$file" "$2/$file"
    done < <(cd -- "$source_dir/$1" && find . -type f -not -name .gitkeep -not -name README.md \
        -not -path '*/__pycache__/*' -not -path '*/tests/*' -printf '%P\0' | sort -z)
}

put 644 calamares/settings.conf etc/calamares/settings.conf
shopt -s nullglob
for file in "$source_dir"/configuration/*.conf; do
    put 644 "configuration/${file##*/}" "etc/calamares/modules/${file##*/}"
done
for file in "$source_dir"/modules/*/; do
    module="$(basename -- "$file")"
    put_tree "modules/$module" "usr/lib/x86_64-linux-gnu/calamares/modules/$module"
done
put_tree branding/nexus etc/calamares/branding/nexus
sed -i "s/@VERSION@/$version/g" "$root/etc/calamares/branding/nexus/branding.desc"

put 755 launcher/nexus-installer.sh usr/bin/nexus-installer
put 755 launcher/run-as-root.sh usr/libexec/nexus-installer/run-as-root
put 644 launcher/nexus-installer.desktop usr/share/applications/nexus-installer.desktop
put 644 launcher/io.github.davidgelmann.NexusInstaller.policy \
    usr/share/polkit-1/actions/io.github.davidgelmann.NexusInstaller.policy
put 644 branding/nexus/logo.svg usr/share/icons/hicolor/scalable/apps/nexus-installer.svg
put 644 packaging/copyright usr/share/doc/nexus-installer/copyright
put 644 packaging/lintian-overrides usr/share/lintian/overrides/nexus-installer
printf '%s\n' "nexus-installer ($package_version) unstable; urgency=medium" '' \
    '  * Built from the NEXUS OS repository. Its Git history lists the changes.' '' \
    " -- $(sed -n 's/^Maintainer: //p' "$source_dir/packaging/control")  $(date -u -R -d "@$SOURCE_DATE_EPOCH")" |
    gzip -9n >"$root/usr/share/doc/nexus-installer/changelog.gz"

mkdir -- "$root/DEBIAN"
installed_size="$(find "$root" -type f -printf '%s\n' | awk '{ total += int(($1 + 1023) / 1024) } END { print total }')"
sed -e "s/@VERSION@/$package_version/" -e "s/@SIZE@/$installed_size/" \
    "$source_dir/packaging/control" >"$root/DEBIAN/control"
(cd -- "$root" && find etc -type f -printf '/%p\n' | sort >DEBIAN/conffiles)
(cd -- "$root" && find etc usr -type f -print0 | sort -z | xargs -0 md5sum >DEBIAN/md5sums)
find "$root" -exec touch --no-dereference --date="@$SOURCE_DATE_EPOCH" {} +

# One thread, because the number of threads can change the compressed file.
dpkg-deb --root-owner-group --threads-max=1 -Zxz --build "$root" "$work/$name" >/dev/null ||
    die "$EXIT_FAILURE" "dpkg-deb failed."
mkdir -p -- "$output"
mv -f -- "$work/$name" "$output/$name"
log_info "Wrote $output/$name"
(cd -- "$output" && sha256sum -- "$name")
