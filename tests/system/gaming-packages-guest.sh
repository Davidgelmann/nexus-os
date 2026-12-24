#!/usr/bin/env bash
# The part of gaming-packages.sh that runs in its throw-away container.
#
# Usage: tests/system/gaming-packages-guest.sh prepare|test
#
#   prepare     set up APT and a part of the desktop, before systemd runs
#   test        install and use the packages for games, while systemd runs
#   -h, --help  show this help
#
# Exit codes: 0 success, 1 failed, 2 usage, 4 not in the container.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/../../tools/lib/common.sh"

[[ "${1:-}" != -h && "${1:-}" != --help ]] || { print_help "$0" && exit 0; }
[[ $# -eq 1 && ("$1" == prepare || "$1" == test) ]] || die "$EXIT_USAGE" "Say prepare or test. See --help."
[[ "$EUID" == 0 && "${container:-}" == docker && "$REPO_ROOT" == /workspace ]] ||
    die "$EXIT_PLATFORM" "This changes the system. Start it through tests/system/gaming-packages.sh."

readonly USER_NAME=tester
readonly USER_ID=1500
readonly STEAM_HOST=repo.steampowered.com
# What the Gaming service installs. The 32-bit libraries have their own entries,
# because APT leaves out a recommended package without an error when it would
# first have to update something, such as the 64-bit libc6.
readonly GAMING=(steam-installer steam-devices gamemode mangohud mesa-vulkan-drivers:i386
    libgl1-mesa-dri:i386 libgamemode0:i386 libgamemodeauto0:i386)
readonly NVIDIA=(580 595-open 620-open)
export DEBIAN_FRONTEND=noninteractive

step() { printf -- '--- %s\n' "$*"; }
fail() { die "$EXIT_FAILURE" "$*"; }
apt_get() { apt-get -qq -y -o Dpkg::Use-Pty=0 "$@"; }

# simulate PACKAGE...: what APT would do goes to /tmp/plan, one "NAME" or
# "NAME:i386" to install in each line of /tmp/new. Nothing may be removed.
simulate() {
    apt-get -s install "$@" >/tmp/plan 2>&1 || { tail -n 30 /tmp/plan >&2 && fail "APT cannot install: $*"; }
    ! grep '^Remv ' /tmp/plan || fail "This would remove packages: $*"
    awk '$1 == "Inst" { print $2 }' /tmp/plan >/tmp/new
}

if [[ "$1" == prepare ]]; then
    # As the image does it, see iso/hooks/live-system.sh.
    install -m 644 /workspace/iso/includes/etc/apt/sources.list.d/ubuntu.sources /etc/apt/sources.list.d/
    dpkg --add-architecture i386
    apt_get update
    apt_get dist-upgrade
    # The parts of the desktop that games use, the services that install
    # packages, and a screen without a monitor.
    apt_get install --no-install-recommends \
        appstream dbus-user-session flatpak kdialog libegl-mesa0 libgl1-mesa-dri libglx-mesa0 libpam-systemd \
        mesa-vulkan-drivers packagekit packagekit-tools pipewire-audio polkitd power-profiles-daemon \
        systemd-sysv unattended-upgrades va-driver-all vulkan-tools xauth xdg-desktop-portal-kde xvfb xwayland
    # A second time, for the catalogue of applications, which appstream turns on.
    apt_get update
    while read -r from to; do
        [[ "$from" != */modules-load.conf && "$from" != */gamemode.rules ]] ||
            install -D -m 644 "/workspace/$from" "/$to"
    done </workspace/distribution/packages/nexus-desktop-defaults/install
    rm -f /usr/sbin/policy-rc.d
    exit 0
fi

# as_user COMMAND...: runs in the session of the user, with a time limit.
as_user() {
    runuser -u "$USER_NAME" -- env -C "/home/$USER_NAME" HOME="/home/$USER_NAME" XDG_RUNTIME_DIR="/run/user/$USER_ID" \
        DBUS_SESSION_BUS_ADDRESS="unix:path=/run/user/$USER_ID/bus" timeout 100 "$@"
}

# allowed ACTION: whether polkit lets a service of the user do ACTION now.
allowed() {
    # shellcheck disable=SC2016 # expanded by the shell in the service
    as_user systemd-run --user --quiet --wait --pipe \
        sh -c 'pkcheck --action-id "com.feralinteractive.GameMode.$1" --process "$$"' sh "$1" >/dev/null 2>&1
}

useradd --create-home --uid "$USER_ID" --shell /bin/bash "$USER_NAME"
loginctl enable-linger "$USER_NAME"
timeout 30 sh -c "until [ -S /run/user/$USER_ID/bus ]; do sleep 0.1; done" || fail "The session did not start."

step "The whole desktop and the packages for games can be installed together"
# shellcheck source=iso/config/release.conf
source /workspace/iso/config/release.conf
[[ "$(dpkg --print-foreign-architectures)" == i386 ]] || fail "i386 is not enabled."
mapfile -t desktop < <(read_list /workspace/distribution/packages/nexus-desktop/packages.txt)
simulate --no-install-recommends "${desktop[@]}"
! grep ':i386$' /tmp/new || fail "The desktop alone needs 32-bit packages."
simulate "${desktop[@]}" "${GAMING[@]}"
printf 'ok %s packages, %s of them 32-bit\n' "$(wc -l </tmp/new)" "$(grep -c ':i386$' /tmp/new)"

step "NVIDIA drivers bring their 32-bit libraries and signed modules for the kernel"
kernel="$(apt-cache depends linux-image-generic | sed -n 's/.*Depends: linux-image-\([0-9].*\)/\1/p' | head -n 1)"
for driver in "${NVIDIA[@]}"; do
    simulate linux-image-generic "nvidia-driver-$driver" "linux-modules-nvidia-$driver-generic"
    for package in "linux-modules-nvidia-$driver-$kernel" "linux-signatures-nvidia-$kernel" \
        "libnvidia-gl-${driver%-open}:i386"; do
        grep -qxF -- "$package" /tmp/new || fail "nvidia-driver-$driver comes without $package."
    done
    # Compiled on the computer, a module has no signature that Secure Boot knows.
    ! grep 'dkms' /tmp/new || fail "nvidia-driver-$driver would compile its module."
    printf 'ok nvidia-driver-%s for %s:' "$driver" "$kernel"
    grep 'nvidia.*:i386$' /tmp/new | paste -sd ' '
done

step "The Store finds Steam in the catalogue of Ubuntu"
appstreamcli get com.valvesoftware.Steam >/tmp/steam || fail "Steam is not in the catalogue."
grep -q '^Package: steam-installer$' /tmp/steam || fail "Another package has Steam: $(</tmp/steam)"

step "PackageKit, which the Store and the Gaming service use, installs everything"
dpkg-query -W -f '${binary:Package}\n' | sort >/tmp/before
ids=()
for name in "${GAMING[@]}"; do
    architecture=amd64
    [[ "$name" != *:i386 ]] || architecture=i386
    [[ "$name" != steam-devices ]] || architecture=all
    version="$(apt-cache policy "$name" | sed -n 's/^  Candidate: //p')"
    [[ -n "$version" && "$version" != '(none)' ]] || fail "The archive has no $name."
    ids+=("${name%:i386};$version;$architecture;")
done
pkcon --plain --noninteractive install "${ids[@]}" >/tmp/pkcon 2>&1 || { tail -n 40 /tmp/pkcon >&2 && fail "PackageKit failed."; }
dpkg-query -W -f '${binary:Package}\n' | sort >/tmp/after
[[ -z "$(comm -23 /tmp/before /tmp/after)" ]] || fail "Removed: $(comm -23 /tmp/before /tmp/after)"
for name in "${GAMING[@]}"; do
    [[ "$(dpkg-query -W -f '${db:Status-Status}' "$name")" == installed ]] || fail "$name is not installed."
done
[[ -z "$(dpkg --audit)" ]] || fail "Unfinished packages: $(dpkg --audit)"
printf 'ok %s new packages\n' "$(comm -13 /tmp/before /tmp/after | wc -l)"

step "Automatic updates work with two architectures"
unattended-upgrade --dry-run >/tmp/upgrade 2>&1 || { cat /tmp/upgrade >&2 && fail "unattended-upgrade failed."; }

step "64-bit Vulkan"
as_user vulkaninfo --summary >/tmp/vulkan 2>&1 || { cat /tmp/vulkan >&2 && fail "vulkaninfo failed."; }
grep 'deviceName *= llvmpipe' /tmp/vulkan || fail "No Vulkan device: $(</tmp/vulkan)"

step "MangoHud measures a Vulkan program"
as_user mkdir -p "/home/$USER_NAME/frames"
as_user env MANGOHUD_CONFIG="output_folder=/home/$USER_NAME/frames,autostart_log=1,log_duration=3" \
    xvfb-run --auto-servernum mangohud vkcube --wsi xcb --c 600 >/tmp/mangohud 2>&1 ||
    { tail -n 30 /tmp/mangohud >&2 && fail "vkcube failed."; }
frames="$(find "/home/$USER_NAME/frames" -name '*.csv' ! -name '*summary*' -exec cat {} + | grep -c '^[0-9.]*,' || true)"
[[ "$frames" -gt 10 ]] || fail "MangoHud recorded $frames frames: $(tail -n 30 /tmp/mangohud)"
printf 'ok %s frame times\n' "$frames"

step "GameMode notices a game"
as_user gamemoderun sleep 20 &
game=$!
for ((i = 0; i < 50; i++)); do
    status="$(as_user gamemoded --status || true)"
    [[ "$status" != 'gamemode is active' ]] || break
    sleep 0.2
done
[[ "$status" == 'gamemode is active' ]] || fail "gamemoded says: $status"
kill "$game"
wait "$game" || true

step "GameMode may change the governor for the person at the computer, and nothing else"
! allowed governor-helper || fail "A user without a session at the screen may change the governor."
# Logs in like the login screen does. The container has no screen, but logind
# has the seat.
systemd-run --quiet --unit nexus-test-login -p User="$USER_NAME" -p PAMName=login \
    -p Environment="XDG_SEAT=seat0 XDG_SESSION_TYPE=wayland XDG_SESSION_CLASS=user" sleep infinity
timeout 20 sh -c "until loginctl show-user '$USER_NAME' -P Display | grep -q .; do sleep 0.2; done" ||
    fail "The login failed: $(journalctl -b -n 20 --no-pager -u nexus-test-login)"
for helper in governor-helper procsys-helper; do
    allowed "$helper" || fail "polkit refuses $helper: $(loginctl show-user "$USER_NAME")"
done
for helper in gpu-helper cpu-helper; do
    ! allowed "$helper" || fail "polkit allows $helper."
done
systemctl stop nexus-test-login

step "The Steam launcher starts and downloads the client"
# The launcher first asks whether to install. This stands in for the answer.
mkdir -p /tmp/answers
printf '%s\n' '#!/bin/sh' 'exit 0' >/tmp/answers/zenity
chmod -R a+rx /tmp/answers
reachable=1
as_user curl --silent --head --fail --max-time 20 "https://$STEAM_HOST/steam/" >/dev/null || reachable=0
steam="/home/$USER_NAME/.steam/debian-installation"
# Steam itself keeps running, so the time limit ends it.
as_user env PATH="/tmp/answers:$PATH" timeout 80 xvfb-run --auto-servernum /usr/games/steam >/tmp/launcher 2>&1 || true
[[ -d "$steam/deb-installer" ]] || fail "The launcher did not get to the download: $(tail -n 20 /tmp/launcher)"
if [[ "$reachable" == 0 ]]; then
    printf 'SKIP %s cannot be reached from here. The launcher stopped at its download.\n' "$STEAM_HOST"
elif [[ -f "$steam/deb-installer/version" && -x "$steam/steam.sh" ]]; then
    printf 'ok client %s, with the right checksum\n' "$(<"$steam/deb-installer/version")"
else
    fail "The client was not installed: $(tail -n 20 /tmp/launcher)"
fi

step "32-bit Vulkan"
# Ubuntu has no 32-bit vulkaninfo. The compiler comes last, because it is not
# part of a computer for games.
apt_get install --no-install-recommends gcc-i686-linux-gnu libc6-dev-i386-cross libvulkan-dev >/dev/null
cat >/tmp/vulkan32.c <<'SOURCE'
#include <stdio.h>
#include <vulkan/vulkan.h>

int main(void)
{
    VkApplicationInfo application = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3};
    VkInstanceCreateInfo info = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &application};
    VkInstance instance;
    VkPhysicalDevice device;
    uint32_t count = 1;
    if (vkCreateInstance(&info, NULL, &instance) != VK_SUCCESS ||
        vkEnumeratePhysicalDevices(instance, &count, &device) < 0 || count == 0) {
        return 1;
    }
    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(device, &properties);
    float priority = 1;
    VkDeviceQueueCreateInfo queue = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &priority};
    VkDeviceCreateInfo wanted = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &queue};
    VkDevice logical;
    if (vkCreateDevice(device, &wanted, NULL, &logical) != VK_SUCCESS) {
        return 2;
    }
    printf("%u-bit: %s, Vulkan %u.%u\n", (unsigned)sizeof(void *) * 8, properties.deviceName,
           VK_API_VERSION_MAJOR(properties.apiVersion), VK_API_VERSION_MINOR(properties.apiVersion));
    return 0;
}
SOURCE
# The archive's headers, without those of the 64-bit C library.
mkdir -p /tmp/headers
ln -sfn /usr/include/vulkan /usr/include/vk_video /tmp/headers/
i686-linux-gnu-gcc -I /tmp/headers -o /tmp/vulkan32 /tmp/vulkan32.c /usr/lib/i386-linux-gnu/libvulkan.so.1 \
    -Wl,--allow-shlib-undefined -Wl,--dynamic-linker=/lib/ld-linux.so.2
chmod a+rx /tmp/vulkan32
as_user /tmp/vulkan32 >/tmp/vulkan 2>&1 || { cat /tmp/vulkan >&2 && fail "32-bit Vulkan does not work."; }
grep '^32-bit: llvmpipe' /tmp/vulkan || fail "Unexpected: $(</tmp/vulkan)"
