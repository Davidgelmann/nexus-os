#!/usr/bin/env bash
# Moves downloaded packages between the root filesystem and a cache folder, for
# iso/build.sh --cache. mmdebstrap runs it as a hook.
#
# Usage: iso/hooks/package-cache.sh load|save ROOT
#
# Environment, set by iso/build.sh: NEXUS_PACKAGE_CACHE, the cache folder.
set -euo pipefail

archives="$2/var/cache/apt/archives"
cache="${NEXUS_PACKAGE_CACHE:?}"
mkdir -p -- "$archives" "$cache"
shopt -s nullglob
case "$1" in
load) files=("$cache"/*.deb) && target="$archives" ;;
save) files=("$archives"/*.deb) && target="$cache" ;;
esac
for file in "${files[@]}"; do
    name="${file##*/}"
    # Our own packages change without a new version, and APT would not notice.
    [[ "$name" != nexus-* ]] || continue
    [[ -e "$target/$name" ]] && continue
    # Two builds can share a cache, so a file must never be there half-written.
    cp -- "$file" "$target/.$name.$$"
    mv -- "$target/.$name.$$" "$target/$name"
done
