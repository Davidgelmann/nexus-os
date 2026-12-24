# 0006: Own small helper for system snapshots

- **Status:** accepted
- **Date:** 23 December 2026

## Context

A person must be able to undo a failed update, from the settings while the
system runs and from the boot menu when it does not. This needs polkit
permission checks, a snapshot before each update, a restore that survives a
power cut and boot entries for the snapshots.

The installer creates one layout: Btrfs with `@` for `/` and `@home` for
`/home`, `/boot` inside `@`, the EFI partition at `/boot/efi`, everything
mounted by subvolume name. LUKS may be below.

## Options

Versions are those in `universe` of Ubuntu 26.04.

| | snapper 0.10.6 | Timeshift 25.12.4 | Own helper |
| --- | --- | --- | --- |
| D-Bus interface | Yes, with its own list of allowed users, no polkit | None, a program for root | Ours, with polkit |
| Snapshot before updates | Yes, APT hook in the package | Not in the package | Yes |
| Undo with `@` mounted by name | No. `snapper rollback` changes the default subvolume, which `subvol=@` ignores | Yes, made for `@` and `@home` | Yes |
| GRUB entries | Not in Ubuntu. `grub-btrfs` is not in the archive | Same | Yes |
| Other strengths | Compares and restores single files, many clean-up rules, years of use | Known interface, also rsync on other file systems, years of use | None |
| Weight | C++ and Boost | GTK 3, VTE, rsync, cron | About 2,000 lines of ours with unit tests, no new program |

**snapper** is the strongest tool, but its rollback expects openSUSE's layout. We
would use it for `btrfs subvolume snapshot` and a list, and still write the
restore, the boot entries and the polkit layer, which are the difficult parts.

**Timeshift** fits the layout and its restore is proven. It has no interface for
other programs except a command line for root, no hook and no boot entries. We
would have to read the output of a program meant for people.

`apt-btrfs-snapshot` only covers the hook and has the same gaps.

## Decision

Write a small helper, `system/nexus-recovery`, on top of `btrfs-progs`. We accept
that it is younger and less tested than both tools, and keep it small: no
schedule, no file comparison, no other file systems. The snapshots are plain
subvolumes, so a person can also use `btrfs` by hand.

### Restore

1. Write the metadata of the coming `before-restore` snapshot, with the UUID of
   the present `@`.
2. Make a writable copy of the chosen snapshot in that place. A subvolume inside
   `@` is not in a snapshot, and Btrfs shows a folder there that nobody can write
   to. The copy gets normal empty folders instead.
3. Mark the restore for the APT hook, check that no program holds the locks of
   dpkg, and write all to the disk.
4. Exchange the names of `@` and the copy (`renameat2` with `RENAME_EXCHANGE`).
   Btrfs does this in one transaction.
5. Write all to the disk.

There is no moment without an `@`. After a power cut the disk has the state
before or after step 4. The UUID tells which: if the subvolume in the
`before-restore` place does not have it, the exchange did not happen, and the
next operation removes the copy.

This works while the system runs. A mounted subvolume stays mounted when it gets
another name, so the running system continues in the replaced one until the
restart. Cancelling is the same exchange again.

Renaming `@` first and then making the new one would also work, but a power cut
between the two steps leaves a computer that does not start. Doing the work
during shutdown or in the initial RAM disk needs code at the worst moment, and a
broken system may never shut down cleanly.

Between the request and the restart, the running system is not `@`. Two things
could then write its new name into the boot loader. Both are stopped:

- The APT hook refuses package changes and says why. They would be lost anyway.
  It looks before and after its snapshot. APT takes the lock first and then runs
  the hook, a restore sets the mark first and then checks the lock, so one of them
  always sees the other.
- `update-grub` fails and leaves the menu as it is.

### Snapshot before an update

APT runs `DPkg::Pre-Invoke` once before it calls dpkg. PackageKit and
`unattended-upgrades` use the same library and configuration. The hook starts a
systemd unit with the same sandbox as the service. If that fails or takes over
60 seconds, the hook says so and the update continues. An update that calls dpkg
several times within five minutes gets one snapshot.

The newest five update snapshots stay, or one when less than 5 GiB is free.
`/etc/nexus/recovery.conf` changes this. Snapshots that people made are never
removed. Neither is the snapshot just made, even if the clock was wrong. When the
disk is full, all but one of the old update snapshots go before a second attempt.

### Starting a snapshot

The menu is in a file beside the snapshots. A script in `/etc/grub.d` includes it
once, so making a snapshot does not run `update-grub`, and the menu is also right
in a restored system with an older `grub.cfg`.

An entry uses the kernel and initial RAM disk in the snapshot. The snapshot is
read-only, so the entry has `systemd.volatile=overlay`: changes stay in memory
and are gone at the restart. `dracut`, the default on Ubuntu 26.04, has the
systemd parts for this in its initial RAM disk. `initramfs-tools`, which the
installer uses because the live system's `casper` needs it, has not. For that
case the package adds a small script that does the same.

A started snapshot is a normal desktop with the person's files. From there,
`RestoreSnapshot` works as usual and replaces the broken `@`.

## Consequences

- The installer must create exactly this layout. Everything else reports
  `Supported = false` with a reason.
- GRUB cannot write to Btrfs, so it cannot remember a failed start. Ubuntu's
  scripts then show the menu for 30 seconds at every start. The installer should
  set `GRUB_RECORDFAIL_TIMEOUT` to a shorter time.
- System data outside `/home` goes back too, including passwords and logs.
- The EFI partition is not covered. On BIOS computers the same is true for the
  part of GRUB outside the file system. A restored `/boot/grub` can then be older
  than that part. This is not tested.
- We maintain code that runs as root. It has one input from people, the
  description, and one from programs, the ID. Both are checked before use.

## Verification

On 24 December 2026 `tests/system/recovery-boot.sh` passed. It starts a small
Ubuntu 26.04 with kernel 7.0 in QEMU, with UEFI and without KVM, once with `dracut`
and once with `initramfs-tools`:

1. APT installed a package that destroyed the initial RAM disk. The hook made one
   snapshot. A user without rights was refused by the real polkit.
2. The next start ended in a kernel panic.
3. The snapshot from the GRUB menu started, with `/` as an overlay. Its restore
   was requested and the virtual machine was killed at once.
4. The restored system started. A second restore was requested: APT and
   `update-grub` refused to work, and the restore was cancelled.
5. The system started again. Removing a package through PackageKit also made one
   snapshot. The hook took 1.8 seconds on this slow, emulated machine. A restore
   was requested, followed by a normal restart.
6. That system started, and the file in `/home` was unchanged throughout.

Tests on Btrfs image files also cover a power cut before the exchange, simulated
by building that state on the disk.

Not tested: LUKS, BIOS computers, Secure Boot, a real installation, `grub-install`
(the test places the signed files itself), a full desktop in a
started snapshot and the password dialog.

## Sources

- [renameat2, exchanging names](https://man7.org/linux/man-pages/man2/rename.2.html)
- [systemd.volatile](https://man7.org/linux/man-pages/man7/kernel-command-line.7.html)
- [snapper and its rollback](http://snapper.io/)
- [Timeshift](https://github.com/linuxmint/timeshift)
- Package contents of `snapper`, `timeshift`, `apt-btrfs-snapshot`, `dracut-core`
  and `grub-common` in Ubuntu 26.04
