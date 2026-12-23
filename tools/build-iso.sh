#!/usr/bin/env bash
# Runs iso/build.sh in the development container. Arguments are passed on.
#
# Usage: tools/build-iso.sh [ARGUMENT]...    (see iso/build.sh --help)
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
exec "$root/tools/container.sh" --iso iso/build.sh "$@"
