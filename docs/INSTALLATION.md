# Installation

NEXUS OS is not ready for real computers. The image that you can build is a live
system: it runs from the ISO, and the installer is not in it yet.

The installer works in virtual machines with a small test image, see
[the results](../installer/README.md#test). Installing from the NEXUS image is
not tested yet.

There is no image to download, because the
[terms for passing one on](decisions/0001-ubuntu-base.md) are not settled.
[BUILDING.md](BUILDING.md#the-bootable-image) explains how to build one and start
it in a virtual machine.

| Phase | What you can do |
| --- | --- |
| 2, now | Run the live image in a virtual machine |
| 5 | Install in a virtual machine |
| After Phase 5 tests pass | Try a spare computer without important data |

## The live session

- It logs in by itself as the user `nexus`. The password is empty, and `sudo`
  asks for none.
- The language is English (United States).
- Files and settings are kept in memory and are gone after a restart. Save
  anything you need elsewhere.
- If the screen stays black, choose "Try NEXUS OS (safe graphics)" in the boot
  menu. "Check this medium for errors" compares the medium with its checksums.

## Rules for testing

- Use a virtual machine. Only virtual machines have been tested, no real
  hardware.
- The image has tools that can change disks, and the live user has full rights.
  Back up everything before you boot a development image on real hardware.
- The live session leaves the computer's disks alone. Ubuntu's own live images
  start using Linux swap partitions, and NEXUS OS turns that off.
- Compare the image with the `.sha256` file from its build before you use a copy:
  `sha256sum -c --ignore-missing nexus-os-0.1.0-dev-amd64.sha256`.

## Expected requirements

These are planning values, not test results. The live session needs no storage.
The boot test uses 4 GB of memory.

| | Minimum | Recommended |
| --- | --- | --- |
| CPU | 64-bit x86, 2 cores | 4 cores |
| Memory | 4 GB | 8 GB, 16 GB for games |
| Storage | 25 GB | 60 GB SSD, and room for games: one large game can take 100 GB |
| Graphics | OpenGL 3.3 | For Windows games: Vulkan 1.3, better 1.4 |
| Firmware | UEFI or BIOS | UEFI with Secure Boot |

### Graphics for games

| Graphics | Driver | What you do |
| --- | --- | --- |
| AMD, Intel | In the image | Nothing |
| NVIDIA GTX 16, RTX 20 and newer | NVIDIA, open kernel modules | Install it once after the installation |
| NVIDIA GTX 750 to GTX 10 | NVIDIA 580, the last one for these cards | The same |
| Older NVIDIA | Nouveau, in the image | Desktop only, not suited to Windows games |

The image has no NVIDIA driver. Until you install it, the desktop can be slow. If the
screen stays black, start with "safe graphics".
[GAMING.md](GAMING.md#set-up) has the steps, and
[decision 0008](decisions/0008-gaming.md) the reasons.

## What the installer will do

1. It asks for language, region, keyboard, disk and user account.
2. It shows a summary. Nothing on the disk has changed at this point.
3. After you confirm, it changes the disk. This cannot be undone.

| Choice | What happens |
| --- | --- |
| Erase disk | **Deletes everything on that disk**, including other systems and recovery partitions |
| Install alongside | Shrinks an existing partition. Back up first: shrinking can fail |
| Manual | You choose each partition yourself |

The default file system is Btrfs. It is needed to undo a failed update, which
is planned for Phase 6. If you choose ext4, that will not be available.

## Beside Windows

- Save your BitLocker recovery key and turn BitLocker off for the drive. The
  installer cannot shrink an encrypted Windows partition.
- Turn off Fast Startup, then shut Windows down fully.
- Windows should stay in the start menu, together with NEXUS OS.
  This is tested with another Linux system, not with Windows itself.
- Windows may show the wrong time afterwards, because NEXUS OS keeps the
  computer's clock in UTC. `timedatectl set-local-rtc 1` in NEXUS OS fixes that.

If Ubuntu or a system based on it is already installed, its entry in the
firmware's boot menu is replaced. Start it from the NEXUS menu instead.

When that other system updates GRUB later, it can take the entry back, and its
menu may not list NEXUS OS. In that system, set `GRUB_DISABLE_OS_PROBER=false`
in `/etc/default/grub` and run `sudo update-grub`. NEXUS OS is then in its menu.

## With encryption

- The passphrase is asked before the start menu appears. Press the same keys as
  in the installer, also on a German keyboard. The program that asks only knows
  the US layout, so the installer stores a second passphrase for the same keys.
- **Do not use characters that need AltGr**, such as @, € or {. They do not work
  at that prompt.
- Use a long passphrase, for example five or more random words. The encryption
  format that works with Secure Boot here, LUKS1, slows down guessing less than
  the newer LUKS2.
- Unlocking can take several seconds. After several wrong passphrases,
  restart the computer to try again.
- There is no way to recover a lost passphrase.
