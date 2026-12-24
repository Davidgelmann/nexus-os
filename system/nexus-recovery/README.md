# nexus-recovery

## Purpose

Undo a failed update. The service makes snapshots of the system, restores one
at the next restart, and puts all of them into the GRUB menu for a system that
no longer starts. Personal files in `/home` are never part of it.

[Decision 0006](../../docs/decisions/0006-recovery.md) explains the design and
compares it with snapper and Timeshift.

## Architecture

`nexus-recoveryd` runs as root and offers
`io.github.davidgelmann.NexusRecovery1` on the system bus. D-Bus starts it on
first use. `nexus-recoveryd update-snapshot` makes the snapshot before an update
and ends.

| Module | Task |
| --- | --- |
| `host` | Paths of the facts about the computer. Tests replace them |
| `layout` | Accepts one disk layout and explains why others do not work |
| `top` | Mounts the top level of the disk for one operation, with a lock |
| `engine` | Create, list, prune, delete, restore, cancel, repair |
| `snapshot` | IDs and the JSON file beside each snapshot |
| `btrfs` | Calls the program `btrfs` with separate arguments |
| `grub` | Writes the menu file beside the snapshots |
| `dpkg` | Asks whether a package manager holds its locks |
| `nested` | Replaces the places of nested subvolumes in a restored system |
| `polkit`, `service` | Permission checks and the D-Bus object |

On the disk:

```text
@                                   the system
@home                               personal files
@nexus-snapshots/20261223-231501       a snapshot, read-only
@nexus-snapshots/20261223-231501.json  its time, kind, description and kernel
@nexus-snapshots/grub.cfg              the menu
```

The files in `data/` belong in these places:

| File | Installed to |
| --- | --- |
| `nexus-recoveryd` (built), `apt-hook` | `/usr/libexec/nexus-recovery/`, mode 755 |
| `io.github.davidgelmann.NexusRecovery1.service` | `/usr/share/dbus-1/system-services/` |
| `io.github.davidgelmann.NexusRecovery1.conf` | `/usr/share/dbus-1/system.d/` |
| `io.github.davidgelmann.NexusRecovery1.policy` | `/usr/share/polkit-1/actions/` |
| `nexus-recovery.service`, `nexus-recovery-update.service` | `/usr/lib/systemd/system/` |
| `initramfs-hook` | `/usr/share/initramfs-tools/hooks/nexus-recovery`, mode 755 |
| `initramfs-script` | `/usr/share/initramfs-tools/scripts/local-bottom/nexus-recovery`, mode 755 |
| `80nexus-recovery` | `/etc/apt/apt.conf.d/` |
| `15_nexus-recovery` | `/etc/grub.d/`, mode 755, then `update-grub` once |
| `recovery.conf` | `/etc/nexus/` |

Permissions: `create`, `delete` and `restore` are separate polkit actions and
each needs an administrator's password. `restore` also covers cancelling.

While a package manager holds the locks of dpkg, `CreateSnapshot` and
`RestoreSnapshot` fail with `Busy`. Only the snapshot before an update is made
then, because APT waits for it.

On a full disk, everything that can still work does. What cannot be written, such
as the menu or the end of a restore, is logged and done by the next operation. For
the snapshot before an update, the service first removes all but one of the old
ones.

`BootedSnapshot` names the snapshot that was started from the GRUB menu.

## Dependencies

At run time: `btrfs-progs`, `polkitd`, `dbus`, systemd, GRUB 2 (`grub-common`)
and `dracut` or `initramfs-tools`. The kernel must support exchanging names on Btrfs, which every
Ubuntu 26.04 kernel does.

## Build and test

```sh
cargo test -p nexus-recovery
```

The tests in `tests/btrfs.rs` and part of `tests/service.rs` work on a real
Btrfs file system in an image file. They need root and loop devices, so a
privileged container. Elsewhere they print `SKIPPED` and pass
(`cargo test -- --nocapture` shows it).

`tests/system/recovery-boot.sh` starts a small Ubuntu in QEMU, breaks it with an
update and repairs it from the GRUB menu.

## Known limitations

- Only the installer's layout works: Btrfs, `@` as `/`, a separate `/home`,
  `/boot` inside `@`, mounted by name. A swap file must be in its own subvolume.
- A restore also takes back everything else outside `/home`: passwords and
  accounts changed since, logs, databases, system-wide Flatpaks and the settings
  in `/etc`.
- Subvolumes inside `@`, such as `/var/lib/machines`, are not in a snapshot.
  After a restore they are in the `before-restore` snapshot, and deleting that
  one deletes them too. The restored system has empty folders in their place, with
  the owner and mode of the subvolumes in the replaced system. If they are gone
  there, the folders belong to root with mode 755. Access lists and the set-user
  and set-group bits are not kept. Finding the places means reading all folders
  of the system, which can take some seconds.
- The EFI partition is not in a snapshot. The boot loader itself is therefore
  not restored. Do not run `grub-install` by hand while a restore waits.
- `before-restore` snapshots stay until somebody deletes them.
- Between the request and the restart, APT refuses to change packages.
- A started snapshot keeps its changes in memory and loses them at the restart.
  Its own initial RAM disk must support this: `dracut` always does,
  `initramfs-tools` does if it ran after this package was installed. Otherwise the
  snapshot starts read-only.
- Snapshots are on the same disk. They are not a backup.
