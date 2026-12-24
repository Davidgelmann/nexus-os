# Installation

NEXUS OS is not ready for real computers. The installer is in development, and
it needs the live image from Phase 2.

Installer tests in virtual machines: TODO-RESULT

## When images exist

| Phase | What you can do |
| --- | --- |
| 2 | Boot a live image in a virtual machine |
| 5 | Install in a virtual machine |
| After Phase 5 tests pass | Try a spare computer without important data |

## Rules for testing

- Use a virtual machine first. Do not install a development build on your main
  computer.
- Back up everything before booting a development image on real hardware.
- Compare the image's SHA-256 checksum with the published one.

## Expected requirements

These are planning values, not test results:

| | Minimum | Recommended |
| --- | --- | --- |
| CPU | 64-bit x86, 2 cores | 4 cores |
| Memory | 4 GB | 8 GB, 16 GB for games |
| Storage | 25 GB | 60 GB SSD |
| Graphics | OpenGL 3.3 | Vulkan 1.3 for Proton |
| Firmware | UEFI or BIOS | UEFI with Secure Boot |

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
  Test result: TODO-RESULT

If Ubuntu or a system based on it is already installed, its entry in the
firmware's boot menu is replaced. Start it from the NEXUS menu instead.

## With encryption

- The passphrase is asked before the start menu appears, **with a US
  keyboard**. On a German keyboard, Y and Z are swapped and most symbols are in
  other places. Use letters and digits, and avoid Y and Z.
- Use a long passphrase, for example five or more random words. The encryption
  format that works with Secure Boot here, LUKS1, slows down guessing less than
  the newer LUKS2.
- Unlocking can take several seconds. After several wrong passphrases,
  restart the computer to try again.
- There is no way to recover a lost passphrase.
