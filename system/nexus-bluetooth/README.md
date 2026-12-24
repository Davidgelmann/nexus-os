# nexus-bluetooth

## Purpose

Offers `io.github.davidgelmann.Nexus1.Bluetooth` on the session bus: Bluetooth
on and off, searching, pairing, connecting and the state of the devices. The
work is done by BlueZ, on the system bus.

## Architecture

| File | Task |
| --- | --- |
| `watcher.rs` | Follows the start, end and signals of BlueZ and keeps `Model` up to date |
| `model.rs` | The objects of BlueZ, the choice of the adapter and the state for clients |
| `service.rs` | The D-Bus interface and its signals |
| `discovery.rs` | One search for several callers |
| `agent.rs` | The pairing agent that BlueZ calls |
| `prompts.rs` | Open questions to the person |
| `pairings.rs` | Pairings that clients started |
| `bluez.rs` | Calls to BlueZ and the translation of its errors |

**Adapter.** The service uses the first powered adapter, else the first.
Turning Bluetooth off turns off every adapter. Otherwise the next one would
take over.

**Agent.** For pairing that a program starts, BlueZ asks the agent of the same
bus connection. For incoming requests it asks the default agent. The first agent
to register is the default, and the next in line follows when it leaves. This
service registers an agent (`KeyboardDisplay`) and never calls
`RequestDefaultAgent`. In a Plasma session, Bluedevil makes that call and
handles incoming requests, while pairing from NEXUS is answered in NEXUS.
Without Bluedevil, the agent of this service is the default by itself.

**Answers.** A request becomes `PairingRequested` and waits for
`AnswerPairing`. After 55 seconds without an answer it is refused. BlueZ itself
waits 60 seconds. Two requests to use a service (not to pair) need no answer:
from a device that is already trusted, and from a device that the person is
pairing at that moment, once this has succeeded.

If a prompt ends without an answer and another one for the same device follows
within half a second, a yes in the first half second of the new prompt gives
`Busy`. It was meant for the old prompt. The prompt stays open, and a no always
counts.

**Addresses.** A device with a private address gets its real one while it is
being paired. BlueZ then changes `Address`, but not the object path. Prompts and
pairings therefore belong to the path. The signals of one prompt all have the
address that the prompt started with, and methods accept both addresses.

**Searches.** A search belongs to its callers and not to the adapter. BlueZ
forgets it when the adapter is turned off or BlueZ restarts. The service starts
it again when an adapter is on, until the caller stops it, leaves the bus or two
minutes have passed.

**Switches.** Requests for `Enabled` or `Discoverable` take turns, so the last
one wins. A setter returns `Failed` if BlueZ does not report the new value
within 2 seconds.

**Restarts.** When BlueZ stops, `Available` becomes false and prompts close.
When it returns, the service reads all objects and registers the agent again. If
one of these fails, it tries again after 1 second, then after 2, 4 and so on up
to 64 seconds, for as long as this BlueZ runs. Calls go to the unique bus name of the running BlueZ, so they never
start it while it is stopping.

**rfkill.** BlueZ 5.85 keeps a blocked adapter with `Powered` false and
`PowerState` `off-blocked`. Setting `Powered` fails with
`org.bluez.Error.Blocked`. Clients get `Failed` with a text that names rfkill.
When the block ends, BlueZ turns the adapter on and `Enabled` follows.

**CancelPairing.** Without a running pairing, BlueZ's own method removes the
keys of the device. That already happens when the device is paired but BlueZ has
not yet replied to `Pair`, because it is reading the services of the device. The
service therefore only calls it while a pairing runs and the device is not
paired. Later, `CancelPairing` gives `NotFound`. `Pair` for a paired device only
makes it trusted.

## Dependencies

The Ubuntu package `bluez`. Tests also need `dbus-daemon` and
`python3-dbusmock`.

## Build and test

```
tools/container.sh cargo test --manifest-path system/Cargo.toml -p nexus-bluetooth
```

`tests/dbusmock.rs` uses the BlueZ template of python-dbusmock. `tests/agent.rs`
uses a small BlueZ in `tests/common/bluez.rs` for what the template lacks: calls
to the agent, the battery and rfkill.

## Known limitations

- If a pairing succeeds in the same moment in which `CancelPairing` is on its way
  to BlueZ, BlueZ removes the new keys. The call gives `NotFound` then.
- Not tested with real hardware or the real `bluetoothd`. The mocks follow the
  source of BlueZ 5.85.
- The service does not lift an rfkill block. The person has to end airplane
  mode or use the hardware switch.
- A device that paired by itself is not trusted. It asks again for each service
  that it uses.
- BlueZ does not say when a code that it showed for an incoming pairing is no
  longer needed. The prompt closes when the device is paired, disconnects or
  disappears, or after 55 seconds.
- With two logged-in users, only one agent is the default. The other user does
  not see incoming requests.
- Setting `Enabled` or `Discoverable` always sends `PropertiesChanged`, even if
  the value was the same. zbus does this for every setter.
