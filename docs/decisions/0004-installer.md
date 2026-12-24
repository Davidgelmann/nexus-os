# 0004: Calamares as the installer

- **Status:** accepted on 24 December 2026, after the tests below
- **Date:** 23 December 2026

## Context

The project plan asks to evaluate Calamares and to check that it fits the base
before committing. The disk layout also decides whether a failed update can be
undone, so it is part of this record.

## Decision

1. **Calamares 3.3.14 from the Ubuntu archive** with one patch, and with our own
   settings, not Ubuntu's flavour settings packages.
2. **Btrfs by default**, with the subvolumes `@` for `/` and `@home` for
   `/home`. `/boot` is a folder inside `@`, so a snapshot of `@` holds the
   kernel that belongs to it. ext4 can be chosen, but then there are no
   snapshots.
3. **Encryption is optional and uses LUKS1**, with `/boot` inside the encrypted
   part.
4. **`initramfs-tools`, not `dracut`**, because `casper` depends on it.
5. **The EFI boot loader ID stays `ubuntu`**, because Ubuntu's signed GRUB only
   looks for its configuration in `/EFI/ubuntu`. Package updates take the ID
   from `GRUB_DISTRIBUTOR`, so `nexus_grub` gives `grub-install` the name
   `Ubuntu` and the menu the name `NEXUS OS`.

## Compatibility with Ubuntu 26.04

Checked on 23 December 2026 in the packages and sources from
`archive.ubuntu.com`, unless a source is linked.

| Component | Version | Finding |
| --- | --- | --- |
| Calamares | 3.3.14-0ubuntu25.26.04.1 | In `universe`. The update from August 2026 fixes the end of an installation with several encrypted partitions |
| KPMcore | 25.12.3 | Used by Calamares for partitions |
| GRUB | 2.14 | See below |
| `casper` | 26.04.2 | Depends on `initramfs-tools` |

Ubuntu adds 11 patches to Calamares. The ones that matter here: it starts
through `sudo` instead of `pkexec`, `/boot` partitions can be limited to
encrypted installs, GRUB's install device is stored for later package updates,
encrypted devices are closed at the end, and a failed package list update need
not stop the installation.

### Bugs reported during development of 26.04

| Bug | What we know | Effect on NEXUS |
| --- | --- | --- |
| [2143930](https://lists.ubuntu.com/archives/foundations-bugs/2026-March/546633.html), Kubuntu installer crash | Ubuntu's settings expected files that `livecd-rootfs` did not provide yet, such as `cdrom.sources`. Not a Calamares fault. We found no entry that closes it by number | None as long as our settings do not use `cdrom.sources` |
| [2142456](https://lists.ubuntu.com/archives/lubuntu-devel/2026-February/002199.html), `dracut` fails on Lubuntu | A missing systemd library while building the start image. We could not confirm a fix | None. We do not use `dracut` |

Launchpad does not allow automated reading of these pages, so their current
status is not confirmed.

### Problems found that need a setting or a workaround

1. **GRUB cannot read a sparse kernel file on Btrfs.** Calamares copies files
   with `rsync -S`, which turns long runs of zeros into holes. We copied a test
   file that way to Btrfs, with and without compression, and GRUB 2.14 stopped
   with "unexpected end of file". Copies without holes were read correctly.
   [Other distributions](https://codeberg.org/Calamares/calamares/issues/2440)
   saw installs that did not start for this reason. `nexus_kernel` writes
   the kernel again without holes before GRUB is set up.
2. **Signed GRUB cannot open LUKS2.** The signed file contains 122 modules,
   among them `luks`, `cryptodisk`, `btrfs` and `zstd`, but not `luks2` or
   `argon2`. [Kubuntu users](https://discourse.ubuntu.com/t/fixing-a-broken-fde-encrypted-boot-on-k-ubuntu-26-04/82326)
   ended in the GRUB rescue shell with LUKS2 and an encrypted `/boot`.
3. **Other systems are missing from the boot menu.** Ubuntu's GRUB defaults set
   `GRUB_DISABLE_OS_PROBER=true`. The installer has to set it to `false`.
   Calamares ignores the `defaults` in `grubcfg.conf` for an existing file
   unless `always_use_defaults` is on.
4. **Calamares can crash while it plans the partitions again**, for example
   after the encryption passphrase is typed. A worker thread deletes the old
   partitions while the window may be painting them. It crashed in our first
   virtual machine test with encryption, and once in about 50 changes in a
   container. Nothing has been written to the disk at that point. The patch in
   `installer/calamares-package` moves the deletion to the window's thread. With
   it, 72 changes caused no crash. It has not been sent to Calamares yet.
5. **A failed key file is only logged.** The system would then not start.
   `nexus_luks` tests the key and stops the installation if it does not work.
6. **Unreadable files are skipped.** Calamares accepts that from `rsync`.
   `nexus_media` reads the whole image before the disk changes.

### Limits we accept

- Two systems with Ubuntu's boot loader ID share the folder `/EFI/ubuntu`.
  Installing NEXUS beside Ubuntu or a relative of it replaces that system's
  entry. It must then start from the NEXUS menu.
- Logical volumes (LVM) have open Calamares bugs, for example
  [2061123](https://launchpad.net/bugs/2061123). We do not offer LVM.
- Calamares cannot shrink every partition. A mounted, damaged or
  BitLocker-encrypted Windows partition has to be prepared in Windows first.

### Maintenance

Calamares moved to Codeberg and is active. Version 3.4.2 came out in
[March 2026](https://calamares.codeberg.page/news) and 3.4.3 around
[September 2026](https://news.tuxmachines.org/n/2026/09/10/Calamares_3_4_3_Linux_Graphical_Installer_Improves_Disk_Partiti.shtml).
Ubuntu 26.04 stays on 3.3.14, where fixes depend on Ubuntu's flavour teams.
3.4.3 also fixes keyboard input on Wayland, which 3.3.14 does not have, so
typing has to be tested in a Plasma Wayland session.

In May 2025, Ubuntu's Technical Board list
[discussed](https://lists.ubuntu.com/archives/technical-board/2025-May/003024.html)
moving all flavours to Ubuntu's own installer. Flavour developers objected.
Calamares may get less attention in Ubuntu later.

## Encryption trade-off

| | `/boot` encrypted, LUKS1 (chosen) | Separate open `/boot`, LUKS2 |
| --- | --- | --- |
| Works with Ubuntu's signed GRUB | Yes | Yes |
| Kernel is part of system snapshots | Yes | No, a restored system may not match its kernel |
| Kernel and start image hidden from a thief | Yes | No |
| Protection against guessing the passphrase | Weaker: PBKDF2 | Stronger: Argon2id needs much memory per guess |
| Keyboard at the passphrase prompt | US layout, see below | The chosen layout |
| Wrong passphrase | GRUB asks a few times, then stops in its rescue shell | Asks again |

PBKDF2 needs almost no memory, so graphics cards can test many passphrases at
once. A long passphrase matters more here than with LUKS2. GRUB's
[US-only prompt](https://bugs.launchpad.net/bugs/1914953) affects German
keyboards: Y and Z are swapped, and most symbols are elsewhere. `nexus_luks`
therefore stores a second passphrase, which is what the same keys give on a US
keyboard. People press the same keys in both places. Characters that need AltGr
have no such counterpart and do not work at the prompt. The second passphrase
is as long as the first, but gives someone who guesses two possible hits.

A key file inside the encrypted start image avoids a second passphrase prompt.
Only root can read the file and the start image. System snapshots contain
both, so an unencrypted copy of a snapshot gives access to the disk.

Move to LUKS2 when Ubuntu's signed GRUB can open it.

## Alternatives

| Option | Why not |
| --- | --- |
| Ubuntu's Flutter-based installer | Closely tied to Canonical's image layout and harder to rebrand. It stays the fallback |
| Ubuntu's Calamares settings for a flavour | They expect `livecd-rootfs` images and use ext4 with a separate `/boot` |
| Unsigned GRUB with LUKS2 | Secure Boot would have to be off |

## Verification

Tested on 24 December 2026 in virtual machines with a small Ubuntu test image.
The open points need the NEXUS live image.

- [x] Installs in a virtual machine, UEFI and BIOS
- [ ] The same from a NEXUS live image
- [x] Encrypted install starts, with `initramfs-tools`
- [x] Dual-boot keeps another Linux system bootable
- [ ] The same with Windows
- [x] The installed disk starts with Secure Boot on
- [ ] The launcher and typing work in a Plasma Wayland session

## Consequences

- We maintain our own Calamares settings and must recheck them when Ubuntu
  updates Calamares or GRUB.
- We build our own Calamares packages for the live image. An installed system
  does not have them.
- The image must contain GRUB for BIOS and UEFI, the signed files and the file
  system tools, so that installing needs no network.
- Recovery after a failed update, planned for Phase 6, needs the Btrfs layout.
  It is not available on ext4.
