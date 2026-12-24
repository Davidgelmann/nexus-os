#!/usr/bin/env bats
# Behaviour of the project scripts: exit codes, dry runs and safety checks.

setup() {
    ROOT="$(cd "$BATS_TEST_DIRNAME/../../.." && pwd)"
    MOCKS="$BATS_TEST_TMPDIR/mocks"
    mkdir -p "$MOCKS"
    printf 'ID=ubuntu\nVERSION_ID="26.04"\n' >"$BATS_TEST_TMPDIR/os-release"
    export NEXUS_OS_RELEASE_FILE="$BATS_TEST_TMPDIR/os-release"
    export CALLS="$BATS_TEST_TMPDIR/calls"
    : >"$CALLS"
}

# mock NAME EXIT_CODE: puts a command first in PATH that records its arguments.
mock() {
    printf '#!/bin/sh\necho "%s $*" >>"$CALLS"\nexit %s\n' "$1" "$2" >"$MOCKS/$1"
    chmod +x "$MOCKS/$1"
    PATH="$MOCKS:$PATH"
}

@test "every script prints help and rejects unknown options" {
    for script in tools/dev-setup.sh tools/build-desktop.sh tools/container.sh tools/validate-build.sh tools/build-system.sh system/build-package.sh tests/system/service-packages.sh iso/build.sh installer/build-package.sh installer/calamares-package/build.sh tests/system/installer/run.sh; do
        run "$ROOT/$script" --help
        [ "$status" -eq 0 ]
        [[ "$output" == *"Usage: $script"* ]]
        run "$ROOT/$script" --no-such-option
        [ "$status" -eq 2 ]
    done
}

@test "an option without its value is a usage error" {
    run "$ROOT/tools/build-desktop.sh" --preset
    [ "$status" -eq 2 ]
    run "$ROOT/iso/build.sh" --output
    [ "$status" -eq 2 ]
}

@test "dev-setup refuses other systems" {
    printf 'ID=ubuntu\nVERSION_ID="24.04"\n' >"$NEXUS_OS_RELEASE_FILE"
    run "$ROOT/tools/dev-setup.sh"
    [ "$status" -eq 4 ]
    [[ "$output" == *"26.04"* ]]
}

@test "dev-setup only reports missing packages by default" {
    mock dpkg-query 1
    mock apt-get 0
    run "$ROOT/tools/dev-setup.sh" --profile vm
    [ "$status" -eq 3 ]
    [[ "$output" == *"qemu-system-x86"* ]]
    ! grep -q apt-get "$CALLS"
}

@test "dev-setup dry run does not call APT" {
    mock dpkg-query 1
    mock apt-get 0
    mock sudo 0
    run "$ROOT/tools/dev-setup.sh" --profile vm --install --dry-run
    [ "$status" -eq 0 ]
    [[ "$output" == *"[dry-run]"*"install"*"ovmf"* ]]
    ! grep -Eq 'apt-get|sudo' "$CALLS"
}

@test "dev-setup does not install without an answer" {
    mock dpkg-query 1
    mock apt-get 0
    mock sudo 0
    run "$ROOT/tools/dev-setup.sh" --profile vm --install <<<"n"
    [ "$status" -eq 3 ]
    ! grep -Eq 'apt-get|sudo' "$CALLS"
}

@test "too little disk space stops with exit code 5" {
    run bash -c "source '$ROOT/tools/lib/common.sh'; require_disk_space /no/such/folder 999999999"
    [ "$status" -eq 5 ]
    [[ "$output" == *"MiB needed"* ]]
}

@test "missing commands are named together" {
    run bash -c "source '$ROOT/tools/lib/common.sh'; require_commands bash nexus-a nexus-b"
    [ "$status" -eq 3 ]
    [[ "$output" == *"nexus-a nexus-b"* ]]
}

@test "run keeps arguments intact and does not evaluate them" {
    run bash -c "source '$ROOT/tools/lib/common.sh'; run printf '%s|' 'a b' '\$(id)' ';ls'"
    [ "$status" -eq 0 ]
    [ "$output" = 'a b|$(id)|;ls|' ]
}

@test "build-desktop reports a failed build" {
    mock cmake 1
    run "$ROOT/tools/build-desktop.sh"
    [ "$status" -eq 1 ]
}

@test "ISO image options are refused for the root filesystem" {
    run "$ROOT/iso/build.sh" --minimal --dry-run
    [ "$status" -eq 2 ]
    run "$ROOT/iso/build.sh" --stage no-such-stage
    [ "$status" -eq 2 ]
}

@test "ISO image dry run writes nothing" {
    # The free disk space of this machine must not decide the result.
    printf '#!/bin/sh\nprintf "Avail\\n99999M\\n"\n' >"$MOCKS/df"
    chmod +x "$MOCKS/df"
    mock mmdebstrap 0
    run "$ROOT/iso/build.sh" --stage image --minimal --dry-run --output "$BATS_TEST_TMPDIR/out"
    echo "$output"
    [ "$status" -eq 0 ]
    [[ "$output" == *"[dry-run]"* ]]
    [ ! -e "$BATS_TEST_TMPDIR/out" ]
    [ ! -s "$CALLS" ]
}

@test "ISO dry run writes nothing" {
    mock mmdebstrap 0
    run "$ROOT/iso/build.sh" --dry-run --output "$BATS_TEST_TMPDIR/out"
    [ "$status" -eq 0 ]
    [[ "$output" == *"snapshot.ubuntu.com"* ]]
    [ ! -e "$BATS_TEST_TMPDIR/out" ]
    [ ! -s "$CALLS" ]
}

# mock_engine EXIT_CODE [VERSION]: a container engine for user ID 1234 that
# keeps the account files it is given and ends "run" with EXIT_CODE.
mock_engine() {
    export ENGINE_STATUS="$1" ENGINE_VERSION="${2:-Docker version 29}"
    export TMPDIR="$BATS_TEST_TMPDIR/tmp with space"
    mkdir -p "$TMPDIR"
    printf '#!/bin/sh\necho 1234\n' >"$MOCKS/id"
    cat >"$MOCKS/docker" <<'ENGINE'
#!/usr/bin/env bash
case "$1" in
--version) echo "$ENGINE_VERSION" ;;
run)
    printf '%s\n' "$@" >"$CALLS"
    for argument in "$@"; do
        case "$argument" in
        *:/etc/passwd:ro) cp -- "${argument%:/etc/passwd:ro}" "$BATS_TEST_TMPDIR/passwd" ;;
        *:/etc/group:ro) cp -- "${argument%:/etc/group:ro}" "$BATS_TEST_TMPDIR/group" ;;
        esac
    done
    exit "$ENGINE_STATUS"
    ;;
esac
ENGINE
    chmod +x "$MOCKS/id" "$MOCKS/docker"
    PATH="$MOCKS:$PATH"
}

@test "container passes on the exit code and removes its temporary files" {
    for code in 0 1 42; do
        mock_engine "$code"
        run "$ROOT/tools/container.sh" some-command 'a b'
        [ "$status" -eq "$code" ]
        grep -qx 'a b' "$CALLS"
        [ -z "$(ls -A "$TMPDIR")" ]
    done
}

@test "container names the host user inside without giving it more rights" {
    mock_engine 0
    run "$ROOT/tools/container.sh" true
    [ "$status" -eq 0 ]
    grep -qx '1234:1234' "$CALLS"
    grep -q '^[a-z]*:x:1234:1234:' "$BATS_TEST_TMPDIR/passwd"
    grep -q '^[a-z]*:x:1234:' "$BATS_TEST_TMPDIR/group"
    [ "$(grep -A 1 -x -e --cap-add "$CALLS")" = $'--cap-add\nSYS_NICE' ]
    ! grep -Eq 'privileged|keep-id' "$CALLS"
}

@test "container keeps the user ID with Podman" {
    mock_engine 0 "podman version 5.7.0"
    run "$ROOT/tools/container.sh" true
    [ "$status" -eq 0 ]
    grep -qx -e --userns=keep-id "$CALLS"
}

@test "container dry run writes nothing" {
    mock_engine 0
    run "$ROOT/tools/container.sh" --dry-run true
    [ "$status" -eq 0 ]
    [[ "$output" == *"[dry-run] docker run"*"/etc/passwd:ro"* ]]
    [ -z "$(ls -A "$TMPDIR")" ]
    [ ! -s "$CALLS" ]
}

@test "validate-build runs only the checks that are asked for" {
    mock shellcheck 0
    run "$ROOT/tools/validate-build.sh" --only structure --only shell-lint --skip structure
    [ "$status" -eq 0 ]
    [ "$output" = "PASS  shell-lint" ]
    # Files from builds are not checked, maintainer scripts are.
    ! grep -Eq '/(target|output|__pycache__)/' "$CALLS"
    grep -q 'system/packaging/nexus-recovery/postinst' "$CALLS"
    run "$ROOT/tools/validate-build.sh" --skip no-such-check
    [ "$status" -eq 2 ]
}

@test "build-package dry run builds nothing" {
    mock cargo 0
    mock dpkg-deb 0
    run "$ROOT/system/build-package.sh" --dry-run --output "$BATS_TEST_TMPDIR/out"
    [ "$status" -eq 0 ]
    [[ "$output" == *"--release --locked"*"nexus-services_"*"nexus-recovery_"* ]]
    [ ! -e "$BATS_TEST_TMPDIR/out" ]
    [ ! -s "$CALLS" ]
}

@test "build-package refuses other systems" {
    printf 'ID=ubuntu\nVERSION_ID="24.04"\n' >"$NEXUS_OS_RELEASE_FILE"
    run "$ROOT/system/build-package.sh" --check
    [ "$status" -eq 4 ]
}

@test "a failed Rust build gives no package" {
    mock cargo 1
    run "$ROOT/system/build-package.sh" --output "$BATS_TEST_TMPDIR/out"
    [ "$status" -eq 1 ]
    [ ! -e "$BATS_TEST_TMPDIR/out" ]
}

@test "the package test names the packages that are missing" {
    mock docker 0
    mkdir -p "$BATS_TEST_TMPDIR/empty"
    run "$ROOT/tests/system/service-packages.sh" "$BATS_TEST_TMPDIR/empty"
    [ "$status" -eq 3 ]
    [[ "$output" == *"nexus-services_"* ]]
}

@test "VERSION is a valid version" {
    [[ "$(<"$ROOT/VERSION")" =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.]+)?$ ]]
}
