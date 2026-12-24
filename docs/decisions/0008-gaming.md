# 0008: Steam from Ubuntu's archive, drivers from Ubuntu

- **Status:** accepted
- **Date:** 24 December 2026

## Context

Phase 7 needs Steam with Proton and a graphics driver that is good enough for
it. Both have parts for 32-bit programs, and the versions of the 64-bit and
32-bit parts must match. NEXUS OS takes its kernel, Mesa and drivers from Ubuntu
26.04 ([decision 0001](0001-ubuntu-base.md)) and has no team to maintain its own.

Versions read from the archive on 24 December 2026, with updates:

| Part | Version |
| --- | --- |
| Kernel | 7.0.0-56 |
| Mesa | 26.2.4 |
| NVIDIA | 580.196.07, 595.112.07, 620.73.04 |
| `steam-installer` | 1:1.0.0.85~ds-2build1, in `multiverse` |

## Options for Steam

| | `steam-installer` | Flathub | Snap | Valve's `.deb` |
| --- | --- | --- | --- | --- |
| Made by | Debian's games team, taken over by Ubuntu | Volunteers. Its page says not verified, affiliated with or supported by Valve | Canonical | Valve |
| 32-bit drivers | From the archive, as dependencies | Own runtime. NVIDIA needs an extension that matches the driver | In the snap | From the archive |
| New package source | None | Flathub, which the Store already uses | `snapd`, which the image does not have | An APT source of Valve |
| GameMode, MangoHud, `nexus-game` | Work directly | Only what the sandbox lets in | Only what the sandbox lets in | Work directly |
| Bugs | Goes to Debian and Ubuntu | Goes to its volunteers | A Valve developer publicly advised against it in January 2024 | Goes to Valve |

All four download the same client from Valve, which then updates itself.

## Decision: Steam

1. **`steam-installer`**, installed by one click in the Control Center and never
   part of the image. It is proprietary software, and Valve's client comes from
   Valve: the package has a small program that downloads it at the first start
   and compares it with a built-in SHA-256.
2. **Steam from Flathub counts as installed** and stays available in the Store.
3. **`i386` is a foreign architecture in the image**, with no `i386` package
   installed. APT can then follow the dependencies of `steam-installer` and the
   recommendations of the NVIDIA packages by itself. The alternative is a helper
   of ours that runs `dpkg --add-architecture` as root.
4. **No NEXUS build of Proton.** Steam installs and updates it.

A 64-bit client does not change point 3. Steam's client for Linux became a
64-bit program with the update of 11 November 2026. Valve's requirements still
ask for 32-bit and 64-bit versions of the libraries and graphics drivers, and
call 64-bit-only systems "not supported".

Ubuntu restricts user namespaces with AppArmor, and Steam needs them for its
containers. The `apparmor` package has a profile for `/usr/games/steam`, the
path of `steam-installer`, that allows them.

### If Ubuntu drops the package

In February 2025 an Ubuntu developer proposed to remove `steam-installer` from
the archive in favour of the snap. The discussion ended in March 2025 without a
recorded decision, and 26.04 has the package. Packages are not normally taken
out of a released version, so this is a risk for the next base, not for this one.

The fallback is Flathub, because the Store, the service and the checks already
know it. Valve's `.deb` comes second: it would need Valve's APT source and key in
the image.

## Decision: graphics drivers

| Graphics | Kernel part | Vulkan and OpenGL | What a person has to do |
| --- | --- | --- | --- |
| AMD | `amdgpu`, in the kernel | Mesa (RADV) | Nothing |
| Intel | `i915` or `xe`, in the kernel | Mesa (ANV) | Nothing |
| NVIDIA Turing (GTX 16, RTX 20) and newer | NVIDIA's open modules | NVIDIA | Install the driver once |
| NVIDIA Maxwell, Pascal, Volta (about GTX 750 to GTX 10) | NVIDIA's proprietary modules, 580 only | NVIDIA | Install the driver once |
| Older NVIDIA | Nouveau, in the kernel | Mesa | Nothing. Not suited to Proton |

- **Everything comes from Ubuntu's archive**, with Ubuntu's updates. No PPA and
  no installer from NVIDIA's website. A PPA is a further party with root rights,
  its packages can block an upgrade, and its kernel modules are not signed with
  a key that Secure Boot knows.
- **NVIDIA through `ubuntu-drivers`.** It knows which driver fits a card. The
  package data agrees with the table: 580 lists a GTX 1060, a Titan V and an RTX
  2060, but 580-open, 595, 595-open and 620-open list only the RTX 2060.
- **580 is the last branch for Maxwell, Pascal and Volta**, says NVIDIA. These
  cards must never be offered 595 or 620. When Ubuntu stops updating 580, they
  have no maintained driver.
- **Open modules for Turing and newer.** NVIDIA recommends them wherever they
  work, and Blackwell (RTX 50) works with nothing else.
- **Ready modules, not DKMS.** Ubuntu builds and signs `linux-modules-nvidia-*`
  for each of its kernels. With them the driver loads under Secure Boot without
  a new key. `nexus-hardware` refuses a DKMS module while Secure Boot is on
  and says why.
- **Nouveau and NVK only until the driver is there.** They show the desktop and
  the installer. The Gaming page then advises NVIDIA's driver.
- **Laptops with two graphics chips** draw the desktop with the built-in one. A
  game gets the fast one through `nexus-game run --gpu discrete`. Switching the
  whole desktop with `prime-select` is left to the person.

### Why Ubuntu's Mesa is enough

DXVK translates Direct3D 8 to 11 to Vulkan. DXVK 3 needs Vulkan 1.4:

| Driver | DXVK 3 needs | 26.04 has |
| --- | --- | --- |
| AMD (RADV) | Mesa 25.0 | 26.2.4 |
| Intel (ANV) and NVK | Mesa 25.1 | 26.2.4 |
| NVIDIA | 575.51.02 | 580.196.07 or newer |

Proton 11 itself still has DXVK 2.7.1, which needs Vulkan 1.3.

A newer Mesa than Ubuntu's gets its own decision when one of these is true:

- Proton stable needs a Vulkan version or extension that Ubuntu's Mesa lacks.
- Current AMD or Intel cards that people buy do not work with it.
- Ubuntu no longer moves 26.04 to newer Mesa versions.

Ubuntu's own newer packages are looked at first, a Mesa of ours last.

## Decision: kernel

`ntsync` gives Wine and Proton the wait functions of Windows inside the kernel.
Linux has it since 6.14, and Ubuntu builds it as a module that nothing loads.
`nexus-desktop-defaults` loads it at start. Proton falls back to its older ways
without it. The kernel itself stays Ubuntu's: another one would need its own
signing key and its own NVIDIA modules.

## Consequences

- **An NVIDIA computer starts without NVIDIA's driver**, also after the
  installation. The live session can be slow or, on very new cards, need the
  "safe graphics" entry. The person needs a network, one installation and one
  restart before playing. In return the image carries no proprietary driver,
  whose terms for passing on would have to be checked.
- Installing Steam adds a large number of 32-bit packages. APT must upgrade both
  architectures together. If an update of one of them is late, APT holds both.
- `multiverse` has no promise of security updates from Canonical. The package is
  a start program, and the client updates itself.
- Steam from the archive is not in a sandbox. It and every game can read the
  person's files. Who does not want that takes the Flathub version.
- Fortnite's anti-cheat asks for more than this system has been shown to give,
  see [GAMING.md](../GAMING.md#needs-care).
- Nothing here has run on a real graphics card yet, see
  [HARDWARE_TESTS.md](../HARDWARE_TESTS.md).

## Sources

Read on 24 December 2026:

- [Discussion about removing `steam-installer`](https://discourse.ubuntu.com/t/time-to-sunset-the-steam-installer-deb/56022)
- [Snap and deb of Steam compared](https://wiki.ubuntu.com/Comparing_snap_and_deb_versions_of_Steam), Ubuntu
- [Valve developer on the snap](https://www.gamingonlinux.com/2024/01/valve-seeing-increasing-bug-reports-due-to-steam-snap-other-methods-recommended/page=3), 17 January 2024
- [Steam on Flathub](https://flathub.org/apps/com.valvesoftware.Steam)
- [64-bit Steam client](https://gamingonlinux.com/2026/11/steam-update-for-november-11-brings-a-64bit-linux-client-steam-achievement-sets-and-more), November 2026
- [Requirements of the new client](https://github.com/ValveSoftware/steam-for-linux/blob/HEAD/README.beta.md) and [of the stable client](https://github.com/ValveSoftware/steam-for-linux/blob/HEAD/README.md), Valve
- [580 as the last series for Maxwell, Pascal and Volta](https://forums.developer.nvidia.com/t/unix-graphics-feature-deprecation-schedule/60588/13), NVIDIA, 1 July 2025
- [Open kernel modules](https://download.nvidia.com/XFree86/Linux-x86_64/595.84/README/kernel_open.html), NVIDIA
- [Drivers that DXVK needs](https://github.com/doitsujin/dxvk/wiki/Driver-support)
- [Proton releases](https://github.com/ValveSoftware/Proton/releases)
- [NTSYNC in Linux 6.14](https://www.gamingonlinux.com/2025/01/ntsync-for-proton-wine-now-in-linux-kernel-6-14-that-should-make-many-steamos-users-happy)
- Package data of `steam-installer`, `apparmor` 5.0.2, `mesa-vulkan-drivers`,
  `nvidia-driver-*` and `linux-modules-nvidia-*` in Ubuntu 26.04
