#!/usr/bin/env bash
# Builds Ubuntu's calamares packages with the patches in patches/.
#
# Usage: installer/calamares-package/build.sh [--output DIR] [--check] [--dry-run]
#
#   --output DIR  where to write the packages, default build/packages
#   --check       check the requirements only
#   --dry-run     print the steps without running them
#   -h, --help    show this help
#
# Installs the build dependencies, so it runs as root in a container only:
#   tools/container.sh --iso installer/calamares-package/build.sh
#
# Exit codes: 0 success, 1 build failed, 2 usage, 3 missing command,
# 4 unsupported platform, 5 not enough disk space.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/../../tools/lib/common.sh"
# shellcheck source=iso/config/release.conf
source "$REPO_ROOT/iso/config/release.conf"

# A new version in Ubuntu needs a look at whether the patches still apply.
readonly VERSION=3.3.14-0ubuntu25.26.04.1
readonly SUFFIX=+nexus1

output="$REPO_ROOT/build/packages"
check_only=0
while [[ $# -gt 0 ]]; do
    case "$1" in
    --output) output="$(option_value "$@")" && shift 2 ;;
    --check) check_only=1 && shift ;;
    --dry-run) DRY_RUN=1 && shift ;;
    -h | --help) print_help "$0" && exit 0 ;;
    *) die "$EXIT_USAGE" "Unknown option: $1" ;;
    esac
done
require_supported_platform
require_commands apt-get dpkg-source dpkg-buildpackage
output="$(realpath -m -- "$output")"
require_disk_space "$output" 3072
if [[ "$check_only" == 1 ]]; then
    log_info "This machine can build calamares $VERSION$SUFFIX."
    exit 0
fi
if [[ "$DRY_RUN" != 1 ]]; then
    [[ "$EUID" -eq 0 && -e /.dockerenv || -e /run/.containerenv ]] ||
        die "$EXIT_USAGE" "This changes installed packages, so it only runs as root in a container."
fi

work="$(mktemp -d)"
trap 'rm -rf -- "$work"' EXIT
chmod 755 -- "$work"
# APT checks the signature of the archive, and through it the source files.
cat >"$work/source.sources" <<EOF
Types: deb-src
URIs: http://archive.ubuntu.com/ubuntu/
Suites: $UBUNTU_CODENAME $UBUNTU_CODENAME-updates
Components: universe
Signed-By: /usr/share/keyrings/ubuntu-archive-keyring.gpg
EOF
run install -m 644 -- "$work/source.sources" /etc/apt/sources.list.d/nexus-source.sources
run apt-get update -q
export DEBIAN_FRONTEND=noninteractive
run apt-get build-dep -y -q --no-install-recommends "calamares=$VERSION"
if [[ "$DRY_RUN" == 1 ]]; then
    log_info "Then: get the source, add the patches, run dpkg-buildpackage, write to $output"
    exit 0
fi

cd -- "$work"
apt-get source -q --download-only "calamares=$VERSION"
dpkg-source --extract calamares_*.dsc source >/dev/null
cd source
for patch in "$REPO_ROOT"/installer/calamares-package/patches/*.patch; do
    cp -- "$patch" debian/patches/
    basename -- "$patch" >>debian/patches/series
    patch -p1 --fuzz=0 --input="$patch"
done
{
    printf 'calamares (%s) %s; urgency=medium\n\n  * Add the patches of NEXUS OS.\n\n' "$VERSION$SUFFIX" "$UBUNTU_CODENAME"
    printf ' -- NEXUS OS developers <Davidgelmann@users.noreply.github.com>  %s\n\n' "$(dpkg-parsechangelog -S Date)"
    cat debian/changelog
} >debian/changelog.new
mv -- debian/changelog.new debian/changelog
DEB_BUILD_OPTIONS="nocheck parallel=$(nproc)" DEB_BUILD_PROFILES=nocheck \
    dpkg-buildpackage --build=binary --no-sign || die "$EXIT_FAILURE" "dpkg-buildpackage failed."
mkdir -p -- "$output"
for package in calamares calamares-data libcalamares3.3 libcalamaresui3.3; do
    mv -f -- ../"${package}_${VERSION}${SUFFIX}"_*.deb "$output/"
done
log_info "Wrote the packages to $output"
