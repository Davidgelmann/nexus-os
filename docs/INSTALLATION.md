# Installation

NEXUS OS cannot be installed yet. There is no bootable image and no installer.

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
