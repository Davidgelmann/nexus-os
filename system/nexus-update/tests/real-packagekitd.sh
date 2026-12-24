#!/usr/bin/env bash
# Tests nexus-update with the real packagekitd, polkitd and apt. It installs
# packages and changes the package sources, so it only runs in a container,
# which has to be thrown away afterwards.
#
# Usage: system/nexus-update/tests/real-packagekitd.sh TEST_PROGRAM
#
#   TEST_PROGRAM  the compiled tests/real_packagekitd.rs
#   -h, --help    show this help
#
# The README of nexus-update shows the commands. Needs root and, for the last
# part, a connection to the Ubuntu archive.
#
# Exit codes: 0 passed, 1 a check failed, 2 usage, 3 a tool is missing,
# 4 not in a container.
set -euo pipefail
umask 022
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/../../../tools/lib/common.sh"

[[ "${1:-}" == -h || "${1:-}" == --help ]] && print_help "$0" && exit 0
[[ $# -eq 1 && -x "$1" ]] || die "$EXIT_USAGE" "Give the compiled test program. See --help."
readonly TEST_PROGRAM="$1"
[[ -e /.dockerenv || -e /run/.containerenv ]] ||
    die "$EXIT_PLATFORM" "This changes the system. Run it in a throw-away container."
[[ "$EUID" == 0 ]] || die "$EXIT_USAGE" "Run this as root."
require_commands dbus-daemon dpkg-deb dpkg-scanpackages gpg runuser

readonly WORK=/srv/nexus-test
readonly REPO="$WORK/repo"
readonly KEY="$WORK/key.gpg"
readonly SOURCES=/etc/apt/sources.list.d

# make_package NAME VERSION [CONTROL_LINE]...: puts a package into the pool.
make_package() {
    local name="$1" version="$2" folder
    shift 2
    folder="$(mktemp -d)"
    mkdir -p "$folder/DEBIAN" "$folder/usr/share/$name" "$REPO/pool"
    printf '%s\n' "$version" >"$folder/usr/share/$name/version"
    printf '%s\n' "Package: $name" "Version: $version" "Architecture: all" \
        "Maintainer: NEXUS tests <root@localhost>" "$@" \
        "Description: Test package $name" >"$folder/DEBIAN/control"
    # Behaves like a package that needs a restart.
    if [[ "$name" == nexus-probe ]]; then
        printf '%s\n' '#!/bin/sh' 'set -e' "[ -z \"\$2\" ] || touch /run/reboot-required" \
            >"$folder/DEBIAN/postinst"
        chmod 755 "$folder/DEBIAN/postinst"
    fi
    chmod 755 "$folder"
    dpkg-deb --root-owner-group --build "$folder" "$REPO/pool/${name}_${version}_all.deb" >/dev/null
    rm -rf -- "$folder"
}

# publish SUITE SIGNED PACKAGE_FILE...: writes the index of one suite.
publish() {
    local suite="$1" signed="$2" dist="$REPO/dists/$1" file staging index checksum
    shift 2
    mkdir -p "$dist/main/binary-amd64"
    staging="$(mktemp -d "$REPO/index.XXXX")"
    for file in "$@"; do
        ln "$REPO/pool/$file" "$staging/"
    done
    (cd -- "$REPO" && dpkg-scanpackages --multiversion "${staging##*/}" 2>/dev/null) |
        sed "s|^Filename: .*/|Filename: pool/|" >"$dist/main/binary-amd64/Packages"
    rm -rf -- "$staging"
    rm -f -- "$dist/Release" "$dist/InRelease"
    index=main/binary-amd64/Packages
    checksum="$(sha256sum "$dist/$index")"
    printf '%s\n' 'Origin: NexusTest' 'Label: NexusTest' "Suite: $suite" "Codename: $suite" \
        "Date: $(LC_ALL=C date -Ru)" 'Architectures: amd64' 'Components: main' 'SHA256:' \
        " ${checksum%% *} $(stat -c %s "$dist/$index") $index" >"$dist/Release"
    [[ "$signed" == yes ]] || return 0
    gpg --batch --quiet --yes --homedir "$WORK/gnupg" --clearsign \
        --output "$dist/InRelease" "$dist/Release"
}

# run_test USER NAME: runs one of the ignored tests of the program.
run_test() {
    local log="$WORK/output"
    log_info "Test $2 as $1"
    runuser -u "$1" -- env HOME=/tmp NEXUS_LOG=debug \
        "$TEST_PROGRAM" --ignored --exact --nocapture --test-threads=1 "$2" 2>&1 | tee "$log"
    grep -q '^test result: ok. 1 passed' "$log" || die "$EXIT_FAILURE" "$2 did not run"
}

installed_version() { dpkg-query -W -f '${Version}' -- "$1" 2>/dev/null || true; }

expect_version() {
    local actual
    actual="$(installed_version "$1")"
    [[ "$actual" == "$2" ]] || die "$EXIT_FAILURE" "$1 has version '$actual', expected '$2'"
    log_info "$1 has version $2"
}

log_info "Preparing the packages"
mkdir -p "$REPO" "$WORK/gnupg" "$WORK/ubuntu-sources"
chmod 700 "$WORK/gnupg"
gpg --batch --quiet --homedir "$WORK/gnupg" --passphrase '' \
    --quick-generate-key 'NEXUS tests' ed25519 sign never
gpg --batch --homedir "$WORK/gnupg" --export >"$KEY"
make_package nexus-probe 1.0
make_package nexus-probe 2.0 "Depends: nexus-probe-data"
make_package nexus-probe 3.0 "Depends: nexus-probe-data"
make_package nexus-probe-data 1.0
make_package nexus-plain 1.0
make_package nexus-plain 2.0
make_package nexus-unsigned 1.0
make_package nexus-unsigned 2.0
publish test yes nexus-probe_1.0_all.deb nexus-plain_1.0_all.deb nexus-probe-data_1.0_all.deb
# Like Ubuntu: the fix is in both archives, and -updates comes first.
publish test-updates yes nexus-probe_2.0_all.deb nexus-plain_2.0_all.deb
publish test-security yes nexus-probe_2.0_all.deb
publish unsigned no nexus-unsigned_2.0_all.deb
find "$SOURCES" -maxdepth 1 -type f -exec mv -t "$WORK/ubuntu-sources" -- {} +
printf '%s\n' 'Types: deb' "URIs: file:$REPO" 'Suites: test test-updates test-security' \
    'Components: main' "Signed-By: $KEY" >"$SOURCES/nexus-test.sources"
dpkg -i "$REPO"/pool/nexus-{probe,plain,unsigned}_1.0_all.deb >/dev/null

log_info "Starting D-Bus and polkit"
useradd --create-home tester
useradd --create-home stranger
printf '%s\n' 'polkit.addRule(function(action, subject) {' \
    '    if (action.id.indexOf("org.freedesktop.packagekit.") == 0) {' \
    '        return subject.user == "tester" ? polkit.Result.YES : polkit.Result.NO;' \
    '    }' '});' >/etc/polkit-1/rules.d/00-nexus-test.rules
mkdir -p /run/dbus
dbus-uuidgen --ensure
dbus-daemon --system --fork
/usr/lib/polkit-1/polkitd --no-debug &

run_test stranger refuses_without_authorization
expect_version nexus-probe 1.0

printf '%s\n' 'Types: deb' "URIs: file:$REPO" 'Suites: unsigned' 'Components: main' \
    'Allow-Insecure: yes' >"$SOURCES/nexus-unsigned.sources"
# PackageKit refuses the lists of this source, apt takes them when told to.
apt-get update -qq -o Acquire::AllowInsecureRepositories=true
run_test tester refuses_untrusted_packages
expect_version nexus-unsigned 1.0
rm -- "$SOURCES/nexus-unsigned.sources"

run_test tester prepares_and_restores_offline_updates
expect_version nexus-probe 1.0
[[ "$(readlink /system-update)" == /var/lib/PackageKit/prepared-update ]] ||
    die "$EXIT_FAILURE" "/system-update does not trigger the update"

log_info "Installing the prepared updates like the next start does"
/usr/libexec/pk-offline-update || log_warn "pk-offline-update could not restart the container"
expect_version nexus-probe 2.0
expect_version nexus-plain 2.0
[[ "$(apt-mark showauto nexus-probe-data)" == nexus-probe-data ]] ||
    die "$EXIT_FAILURE" "The new dependency counts as installed by hand"

rm -f /run/reboot-required
publish test-updates yes nexus-probe_3.0_all.deb nexus-plain_2.0_all.deb
run_test tester installs_updates_now
expect_version nexus-probe 3.0

log_info "Testing with the Ubuntu archive"
rm -- "$SOURCES/nexus-test.sources"
mv -t "$SOURCES" -- "$WORK"/ubuntu-sources/*
run_test tester installs_ubuntu_updates
log_info "All tests with the real packagekitd passed"
