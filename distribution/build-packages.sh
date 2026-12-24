#!/usr/bin/env bash
# Builds the NEXUS OS Debian packages from distribution/, branding/ and desktop/.
#
# Usage: distribution/build-packages.sh --output DIR [--dry-run]
#
#   --output DIR  where to write the .deb files, created if missing
#   --dry-run     check the requirements and print the steps only
#   -h, --help    show this help
#
# Environment:
#   SOURCE_DATE_EPOCH  file times in the packages, default 1 January 2026.
#                      iso/build.sh passes the time of the archive snapshot.
#
# The same sources and tools give byte-identical packages. Only DIR and a
# temporary folder are written. Older NEXUS packages in DIR are replaced. Run it
# through: tools/container.sh distribution/build-packages.sh --output build/packages
#
# Exit codes: 0 success, 1 build failed, 2 usage, 3 missing command,
# 4 unsupported platform, 5 not enough disk space.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/../tools/lib/common.sh"

# nexus-shell comes after nexus-apps, because it gets the files that are left.
readonly PACKAGES=(nexus-branding nexus-desktop-defaults nexus-apps nexus-shell nexus-desktop)

output=""
while [[ $# -gt 0 ]]; do
    case "$1" in
    --output)
        output="$(option_value "$@")"
        shift 2
        ;;
    --dry-run) DRY_RUN=1 && shift ;;
    -h | --help) print_help "$0" && exit 0 ;;
    *) die "$EXIT_USAGE" "Unknown option: $1" ;;
    esac
done
[[ -n "$output" ]] || die "$EXIT_USAGE" "--output is required. See --help."

require_supported_platform
require_commands cmake c++ dpkg-deb dpkg-shlibdeps gzip grub-mkfont ninja strip
output="$(realpath -m -- "$output")"
require_disk_space "$output" 200

export SOURCE_DATE_EPOCH="${SOURCE_DATE_EPOCH:-1767225600}"
[[ "$SOURCE_DATE_EPOCH" =~ ^[0-9]+$ ]] || die "$EXIT_USAGE" "SOURCE_DATE_EPOCH must be a number"
export LC_ALL=C.UTF-8 TZ=UTC
# The caller's compiler flags would change the program.
unset CFLAGS CXXFLAGS CPPFLAGS LDFLAGS DESTDIR
umask 022

nexus_version="$(<"$REPO_ROOT/VERSION")"
# "~" sorts before nothing, so 0.1.0~dev is older than 0.1.0.
version="${nexus_version/-/\~}"

# fill FILE...: replaces the placeholders in packaging templates.
fill() {
    sed -i -e "s/@VERSION@/$version/g" -e "s/@NEXUS_VERSION@/$nexus_version/g" \
        -e "s/@VERSION_ID@/${nexus_version%%-*}/g" -- "$@"
}

# install_files PACKAGE ROOT: copies what PACKAGE's "install" and "links" files
# list. Install lines are "SOURCE TARGET", both relative, where a source ending
# in "/" stands for the folder's content. Link lines are "TARGET LINK".
install_files() {
    local meta="$REPO_ROOT/distribution/packages/$1" root="$2" from to
    while read -r from to; do
        if [[ "$from" == */ ]]; then
            mkdir -p -- "$root/$to"
            cp -r --no-preserve=all -- "$REPO_ROOT/$from." "$root/$to"
        else
            mkdir -p -- "$(dirname -- "$root/$to")"
            cp --no-preserve=all -- "$REPO_ROOT/$from" "$root/$to"
        fi
    done < <([[ ! -f "$meta/install" ]] || read_list "$meta/install")
    while read -r to from; do
        mkdir -p -- "$(dirname -- "$root/$from")"
        ln -s -- "$to" "$root/$from"
    done < <([[ ! -f "$meta/links" ]] || read_list "$meta/links")
}

# GRUB reads its own bitmap font format.
extra_nexus-branding() {
    local fonts="$1/usr/share/nexus/grub/theme" inter=/usr/share/fonts/opentype/inter size
    # It warns about every font feature that it cannot use, hundreds of times.
    for size in 18 24; do
        grub-mkfont --size="$size" --name="Inter Regular" --output="$fonts/inter-$size.pf2" \
            "$inter/Inter-Regular.otf" 2>"$work_dir/font.log" || {
            tail -n 5 -- "$work_dir/font.log" >&2
            die "$EXIT_FAILURE" "Converting the boot menu font failed."
        }
    done
    fill "$1/usr/lib/os-release" "$1"/usr/share/nexus/os/*
    chmod 755 -- "$1/usr/share/nexus/os/motd-help"
}

extra_nexus-desktop-defaults() {
    # Netplan warns about configuration that others can read.
    chmod 600 -- "$1/usr/lib/netplan/00-nexus-network-manager.yaml"
    # Plasma writes the colours of the chosen scheme to each user's own settings.
    # The login screen has no such settings and reads the system defaults.
    printf '\n' >>"$1/etc/xdg/kdeglobals"
    sed -e '/^#/d' -- "$REPO_ROOT/desktop/nexus-session/color-schemes/NexusDark.colors" >>"$1/etc/xdg/kdeglobals"
}

# One list, easy to read and compare, makes the dependencies.
extra_nexus-desktop() {
    local list
    list="$(read_list "$REPO_ROOT/distribution/packages/nexus-desktop/packages.txt" | paste -sd, | sed 's/,/, /g')"
    sed -i "s/@PACKAGE_LIST@/$list/" -- "$1/DEBIAN/control"
}

# Compiles the shell and the applications once, into $work_dir/compiled.
compile_programs() {
    local build="$work_dir/build" map
    [[ ! -d "$work_dir/compiled" ]] || return 0
    # Neither the source nor the build path may end up in the programs.
    map="-ffile-prefix-map=$REPO_ROOT=/usr/src/nexus-os -ffile-prefix-map=$build=/usr/src/nexus-os/build"
    if ! {
        cmake -S "$REPO_ROOT" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_SYSCONFDIR=/etc -DCMAKE_CXX_FLAGS="$map" \
            -DCMAKE_SKIP_RPATH=ON -DBUILD_TESTING=OFF &&
            cmake --build "$build" &&
            DESTDIR="$work_dir/compiled" cmake --install "$build"
    } >"$work_dir/compile.log" 2>&1; then
        tail -n 40 -- "$work_dir/compile.log" >&2
        die "$EXIT_FAILURE" "Compiling the shell and the applications failed."
    fi
}

# finish_programs PACKAGE ROOT: strips the programs and records the libraries
# that they link to. QML modules are loaded at run time, so the control file
# lists those.
finish_programs() {
    local package="$1" root="$2" libraries programs
    # The session's start program is a script.
    mapfile -t programs < <(grep -lU $'^\x7fELF' -- "$root"/usr/bin/*)
    [[ ${#programs[@]} -gt 0 ]] || die "$EXIT_FAILURE" "$package has no programs."
    strip --strip-unneeded --remove-section=.comment --remove-section=.note -- "${programs[@]}"

    # dpkg-shlibdeps insists on a source package layout around it.
    mkdir -p -- "$work_dir/shlibs/debian"
    printf 'Source: %s\n\nPackage: %s\nArchitecture: amd64\n' "$package" "$package" >"$work_dir/shlibs/debian/control"
    libraries="$(cd -- "$work_dir/shlibs" && dpkg-shlibdeps -O "${programs[@]}")"
    sed -i "s/@SHLIBS@/${libraries#shlibs:Depends=}/" -- "$root/DEBIAN/control"
}

# Takes the files of each folder in apps/ that makes a program.
extra_nexus-apps() {
    local root="$1" folder name file
    compile_programs
    for folder in "$REPO_ROOT"/apps/nexus-*/; do
        name="$(basename -- "$folder")"
        [[ "$name" != nexus-appkit ]] || continue
        # Every application has a desktop file, named in its folder.
        [[ -f "$work_dir/compiled/usr/bin/$name" ]] || die "$EXIT_FAILURE" "$name was not built."
        for file in "$folder"io.github.davidgelmann.*.desktop; do
            file="usr/share/applications/${file##*/}"
            [[ -f "$work_dir/compiled/$file" ]] || die "$EXIT_FAILURE" "$name has no desktop file."
            install -D -m 644 -- "$work_dir/compiled/$file" "$root/$file"
        done
        install -D -m 755 -- "$work_dir/compiled/usr/bin/$name" "$root/usr/bin/$name"
    done
    install -d -- "$root/etc/xdg"
    cp -r -- "$work_dir/compiled/etc/xdg/autostart" "$root/etc/xdg/"
    finish_programs nexus-apps "$root"
}

# Everything that is not in nexus-apps.
extra_nexus-shell() {
    local root="$1" file
    compile_programs
    cp -r -- "$work_dir/compiled/." "$root/"
    while IFS= read -r -d '' file; do
        rm -f -- "$root/$file"
    done < <(cd -- "$work_dir/nexus-apps" && find usr/bin usr/share/applications etc/xdg -type f -print0)
    find "$root/etc" -type d -empty -delete
    finish_programs nexus-shell "$root"
}

build_package() {
    local package="$1" root="$work_dir/$1" script size architecture
    local meta="$REPO_ROOT/distribution/packages/$package"
    mkdir -p -- "$root/DEBIAN" "$root/usr/share/doc/$package"
    # The checkout's permissions depend on the user's umask, so set all of them.
    cp --no-preserve=all -- "$meta/control" "$root/DEBIAN/control"
    for script in preinst postinst prerm postrm; do
        [[ ! -f "$meta/$script" ]] || install -m 755 -- "$meta/$script" "$root/DEBIAN/$script"
    done
    install_files "$package" "$root"
    if declare -F "extra_$package" >/dev/null; then
        "extra_$package" "$root"
    fi

    cp --no-preserve=all -- "$REPO_ROOT/distribution/packages/copyright" "$root/usr/share/doc/$package/copyright"
    {
        printf '%s (%s) resolute; urgency=medium\n\n' "$package" "$version"
        printf '  * Development build. History: https://github.com/Davidgelmann/nexus-os\n\n'
        printf ' -- NEXUS OS contributors <noreply@github.com>  %s\n' "$(date -u -R -d "@$SOURCE_DATE_EPOCH")"
    } | gzip -9n >"$root/usr/share/doc/$package/changelog.gz"

    # Every file under /etc is a setting that upgrades must not overwrite.
    if [[ -d "$root/etc" ]]; then
        (cd -- "$root" && find etc -type f -printf '/%p\n' | sort) >"$root/DEBIAN/conffiles"
    fi
    (cd -- "$root" && find . -path ./DEBIAN -prune -o -type f -printf '%P\0' | sort -z | xargs -0 md5sum) \
        >"$root/DEBIAN/md5sums"
    fill "$root/DEBIAN/control"
    # Counted from file sizes: "du" would depend on the file system.
    size="$(find "$root" -path "$root/DEBIAN" -prune -o -type f -printf '%s\n' | awk '{ kib += int(($1 + 1023) / 1024) } END { print kib + 0 }')"
    sed -i "/^Description:/i Installed-Size: $size" -- "$root/DEBIAN/control"

    find "$root" -exec touch --no-dereference --date="@$SOURCE_DATE_EPOCH" {} +
    architecture="$(sed -n 's/^Architecture: //p' "$root/DEBIAN/control")"
    dpkg-deb --root-owner-group --threads-max=1 -Zxz --build -- "$root" \
        "$work_dir/debs/${package}_${version}_$architecture.deb" >/dev/null
}

if [[ "$DRY_RUN" == 1 ]]; then
    for package in "${PACKAGES[@]}"; do
        run build_package "$package"
    done
    log_info "Would write ${#PACKAGES[@]} packages, version $version, to $output"
    exit 0
fi

work_dir="$(mktemp -d)"
trap 'rm -rf -- "$work_dir"' EXIT
mkdir -- "$work_dir/debs"
for package in "${PACKAGES[@]}"; do
    log_info "Building $package $version"
    build_package "$package"
done

# Finished files replace old ones only after all packages were built.
mkdir -p -- "$output"
for package in "${PACKAGES[@]}"; do
    rm -f -- "$output/${package}_"*.deb
done
mv -- "$work_dir"/debs/*.deb "$output/"
(cd -- "$output" && sha256sum -- nexus-*.deb)
