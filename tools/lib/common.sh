# shellcheck shell=bash
# shellcheck disable=SC2034 # constants are used by the scripts that source this
# Shared helpers for NEXUS OS scripts. Source this file, do not run it.

# Exit codes used by every script in this repository.
readonly EXIT_FAILURE=1         # a build step or check failed
readonly EXIT_USAGE=2           # wrong arguments
readonly EXIT_MISSING=3         # a required command or package is missing
readonly EXIT_PLATFORM=4        # unsupported operating system or CPU
readonly EXIT_DISK=5            # not enough free disk space
readonly EXIT_NOT_IMPLEMENTED=6 # planned for a later phase

readonly NEXUS_BASE_VERSION=26.04
REPO_ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"
readonly REPO_ROOT

export DRY_RUN="${DRY_RUN:-0}"

log_info() { printf '[info] %s\n' "$*"; }
log_warn() { printf '[warn] %s\n' "$*" >&2; }
log_error() { printf '[error] %s\n' "$*" >&2; }

# die EXIT_CODE MESSAGE...
die() {
    local code="$1"
    shift
    log_error "$*"
    exit "$code"
}

# Runs a command, or only prints it in dry-run mode. Arguments are never
# passed through a second shell.
run() {
    if [[ "$DRY_RUN" == 1 ]]; then
        printf '[dry-run]'
        printf ' %q' "$@"
        printf '\n'
        return 0
    fi
    "$@"
}

# option_value OPTION [VALUE]: prints VALUE or stops with a usage error.
option_value() {
    [[ $# -ge 2 && -n "$2" ]] || die "$EXIT_USAGE" "$1 needs a value"
    printf '%s\n' "$2"
}

# require_commands COMMAND...: names everything missing at once.
require_commands() {
    local missing=() name
    for name in "$@"; do
        command -v "$name" >/dev/null || missing+=("$name")
    done
    [[ ${#missing[@]} -eq 0 ]] ||
        die "$EXIT_MISSING" "Missing commands: ${missing[*]}. Run tools/dev-setup.sh to see which packages to install, or use tools/container.sh."
}

# os_release_field KEY: reads one field without executing the file.
os_release_field() {
    local file="${NEXUS_OS_RELEASE_FILE:-/etc/os-release}"
    [[ -r "$file" ]] || return 0
    sed -n "s/^$1=//p" "$file" | head -n 1 | tr -d "\"'"
}

is_supported_platform() {
    [[ "$(os_release_field ID)" == ubuntu &&
    "$(os_release_field VERSION_ID)" == "$NEXUS_BASE_VERSION" &&
    "$(uname -m)" == x86_64 ]]
}

require_supported_platform() {
    is_supported_platform ||
        die "$EXIT_PLATFORM" "This needs Ubuntu $NEXUS_BASE_VERSION on x86_64, found $(os_release_field ID) $(os_release_field VERSION_ID) on $(uname -m). Use tools/container.sh instead."
}

# require_disk_space PATH MEBIBYTES: PATH may not exist yet.
require_disk_space() {
    local path="$1" needed="$2" available
    while [[ ! -e "$path" ]]; do
        path="$(dirname -- "$path")"
    done
    available="$(df --output=avail -BM -- "$path" | tail -n 1 | tr -dc '0-9')"
    [[ "$available" -ge "$needed" ]] ||
        die "$EXIT_DISK" "Not enough disk space at $path: $available MiB free, $needed MiB needed."
}

# read_list FILE: prints the entries of a package list without comments.
read_list() {
    [[ -r "$1" ]] || die "$EXIT_FAILURE" "Cannot read $1"
    sed -e 's/#.*//' -e 's/[[:space:]]*$//' -e '/^$/d' -- "$1"
}

# Prints the comment block at the top of a script as its help text.
print_help() {
    sed -n '2,/^[^#]/{/^#/{s/^# \{0,1\}//;p}}' "$1"
}
