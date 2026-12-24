# nexus-hardware

## Purpose

Shows what is in this computer and installs extra drivers. It offers
`io.github.davidgelmann.Nexus1.Hardware` on the session bus. The contract is
`system/interfaces/io.github.davidgelmann.Nexus1.Hardware.xml`.

## Architecture

| File | Task |
| --- | --- |
| `service.rs` | The D-Bus object, its state and its jobs |
| `summary.rs` | The computer: `/proc`, DMI or device tree, and systemd-hostnamed |
| `devices.rs` | PCI and USB devices, and what the kernel made of them, from `/sys` |
| `names.rs` | Names from the `pci.ids` database |
| `drivers.rs` | Runs `ubuntu-drivers` and reads its output |

- `start` reads the files at once. systemd-hostnamed and `systemd-detect-virt`
  follow in the background. Without them the values from `/sys` stay.
- What hostnamed tells wins over DMI. A new hostname arrives with its signal.
- A device ID is the bus and the kernel's name, such as `pci:0000:01:00.0`.
  Bridges and USB hubs are left out. USB devices name themselves.
- Serial numbers are never read.
- `ubuntu-drivers devices` needs no root rights. It prints errors of apt and
  still succeeds, so unexpected output counts as an error.
- `InstallDriver` also installs the package with ready kernel modules that
  `ubuntu-drivers list` names. Without it apt would build them with DKMS.
- `InstallDriver` returns its job at once. If `ubuntu-drivers` has not run yet,
  the job finds out whether it offers the package, and ends with
  `InvalidArgument` if not.
- If only DKMS modules exist and Secure Boot is on, the job fails with an
  explanation. The kernel would not load such modules without a new key.
- `nexus-core` runs the PackageKit transaction, also for `nexus-gaming`.
- PackageKit gets the flag "only trusted", which rejects unsigned packages, and
  the hint `interactive=true`. Without the hint it never asks for a password.
- PackageKit's apt backend reports some failures as success. So the packages
  are looked up again after the installation.
- The stages of a job are `preparing`, `waiting`, `authorizing`, `downloading`
  and `installing`.

## Dependencies

Ubuntu packages at runtime: `ubuntu-drivers-common`, `packagekit`, `pci.ids` and
`systemd`. `dpkg-query` is part of `dpkg`. Without `pci.ids` devices have
numbers such as `0x8086` instead of names. Without `ubuntu-drivers-common`,
`ListDrivers` returns `NotAvailable`.

## Build and test

```sh
tools/container.sh sh -c 'cd system && cargo test -p nexus-hardware'
```

The tests make their own `/sys` tree and use private buses. The output of
`ubuntu-drivers` in `tests/data` was recorded from version 1:0.10.9ubuntu0.2
with the modalias of a GeForce RTX 4090. One test talks to the real PackageKit
daemon. It only runs as root and says so otherwise.

This shows the inventory of the real computer:

```sh
cargo test -p nexus-hardware -- --ignored --nocapture real_inventory
```

## Known limitations

- New devices appear after `Refresh`, not by themselves.
- A running installation cannot be cancelled. The contract has no method for it.
- `memoryBytes` is what the kernel can use, a little less than what is built in.
- `cpuModel` is empty on most ARM computers, whose kernel gives no name.
- `ubuntu-drivers` cannot see processor details from DMI without root rights, so
  packages that depend on them are missing.
- A computer usually has to restart before it uses a new graphics driver. The
  contract has no way to say so.
