# nexus-power

## Purpose

Offers `io.github.davidgelmann.Nexus1.Power` on the session bus: batteries,
power profiles, the brightness of the built-in display, and suspend, hibernate,
reboot and power off. `system/interfaces/` has the contract.

## Architecture

The crate runs inside `nexus-services` as the user, without extra rights.

| File | Task |
| --- | --- |
| `lib.rs` | The D-Bus object and the start |
| `state.rs` | The state, and one signal for all properties that changed |
| `watch.rs` | Follows a system service through start, change and restart |
| `upower.rs`, `profiles.rs`, `logind.rs` | One system service each |
| `arrival.rs` | Tells which request for a brightness came last |
| `backlight.rs` | Finds and reads the backlight in sysfs |
| `uevent.rs` | Hears about brightness changes from the kernel |
| `bus.rs` | Properties, time limits and error names |

**Watching.** A signal of a service only wakes its loop. The loop waits 50 ms
for the end of the burst and reads everything again. When the name loses its
owner, the values become empty. Only the first read may start a service.

**Devices.** `id` is the last part of the UPower path. `kind` is the name that
UPower uses, such as `battery`, `ups`, `mouse`, `keyboard`, `headset` or
`unknown`. Mains adapters and empty bays are left out. A UPS is in `Devices`
but does not set `HasBattery`.

**Brightness: which device.** Type `firmware` comes before `platform` and
`raw`, as the kernel recommends. With several of one type, the one whose
connector is enabled wins.

**Brightness: lowest value.** This interface never writes level 0, which
switches the light of many panels off. It writes at least 1 % of the maximum,
rounded up, and at least level 1. `Brightness = 0` gives that level, and the
property then shows it. If another program chose 0, the property shows 0.

**Brightness: writing.** logind `SetBrightness` on the session `auto` writes the
value. logind allows it only for the session in the foreground. When a client
sends many values at once, old ones are skipped and the last one wins. All
clients share one order.

**Brightness: changes by others.** inotify does not see what the kernel changes
in sysfs. The kernel sends a `change` uevent for each write to a backlight and
for each brightness key that a driver handles, so the crate listens to those on
a netlink socket. This also covers devices that appear or go away. It reads the
value again after signals of UPower, power-profiles-daemon and logind too,
because firmware can change it on its own then.

**Actions.** An action is in `Actions` if logind answers exactly `yes` or
`challenge`. `no`, `na` and the answers about inhibitors leave it out. `Perform`
asks logind again before it acts, and returns `InvalidArgument` for an unknown
name and `NotAvailable` for an action that is not allowed now.

**Passwords.** Power actions and the profile set the flag for interactive
authorization, so polkit may ask. These calls have no time limit.

## Dependencies

UPower, power-profiles-daemon 0.20 or later, logind and a kernel with
`/sys/class/backlight`. Each can be missing. Ubuntu packages: `upower`,
`power-profiles-daemon`, `systemd`, `polkitd`. The Rust crate `rustix` gives safe
access to the netlink socket.

The old name `net.hadess.PowerProfiles` is not used. Version 0.30 in Ubuntu 26.04
offers both names.

## Build and test

```sh
cd system
cargo test -p nexus-power
cargo clippy -p nexus-power --all-targets -- -D warnings
```

The tests use private buses, python-dbusmock, and the real `upowerd` and
`power-profiles-daemon`, the latter with its fake driver. One test is ignored,
because it needs an event of the real kernel. To run it, start
`cargo test -p nexus-power receives_kernel -- --ignored` and then write `change`
to `/sys/class/mem/null/uevent` as root.

## Known limitations

- Not tested on a computer with a battery or a backlight, nor with the real
  logind.
- If firmware changes the brightness without telling the kernel, the property is
  old until the next event listed above.
- logind has no signal for `Actions`. The list is read again after its other
  signals, such as those about inhibitors and sessions. After a change without
  one, such as new swap space, it is old until the next signal or `Perform`.
- `Brightness` is a linear part of the hardware range. The eye sees equal steps
  as larger at the dark end.
- Displays connected by cable (DDC/CI) are not supported.
- A successful write of `Brightness` or `Profile` is announced even if the value
  was the same before.
- The service must be allowed to use `AF_NETLINK` sockets if its systemd unit
  limits address families.
