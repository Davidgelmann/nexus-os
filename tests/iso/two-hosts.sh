#!/usr/bin/env bash
# shellcheck disable=SC2034,SC2154 # shared with the scripts that source this
# Helpers for the reproducibility tests. Source this file, do not run it.
# The calling script sets work_dir and root.

# Unlikely to occur in a package, so finding it means that host state leaked.
marker=nexus-leak-marker

# build_on_host HOST UMASK TIMEZONE LOCALE OUTPUT [ARGUMENT]...: runs
# iso/build.sh with the arguments in own UTS and mount namespaces, so the
# changes are invisible outside.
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
            exec "${@:4}"
        ' bash "$host" "$fake" "$2" "$root/iso/build.sh" --output "$5" "${@:6}"
}

failed=0
problem() {
    echo "FAIL: $*" >&2
    failed=1
}
