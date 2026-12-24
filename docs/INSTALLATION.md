# Installation

NEXUS OS cannot be installed yet. The image that you can build is a live system:
it runs from the ISO and has no installer.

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

- Use a virtual machine. Starting from a USB stick and running on real hardware
  have not been tested.
- The image has tools that can change disks, and the live user has full rights.
  Back up everything before you boot a development image on real hardware.
- `casper`, which starts the live session, also turns on Linux swap partitions
  that it finds on some disks, and may write to them.
- Compare the image with the `.sha256` file from its build before you use a copy:
  `sha256sum -c --ignore-missing nexus-os-0.1.0-dev-amd64.sha256`.

## Expected requirements

These are planning values, not test results. The live session needs no storage.
The boot test uses 4 GB of memory.

| | Minimum | Recommended |
| --- | --- | --- |
| CPU | 64-bit x86, 2 cores | 4 cores |
| Memory | 4 GB | 8 GB, 16 GB for games |
| Storage | 25 GB | 60 GB SSD |
| Graphics | OpenGL 3.3 | Vulkan 1.3 for Proton |
| Firmware | UEFI or BIOS | UEFI with Secure Boot |
