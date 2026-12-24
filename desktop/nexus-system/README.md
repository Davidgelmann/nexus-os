# Nexus.System

## Purpose

The QML client of the NEXUS services on D-Bus. The shell and the applications
use it, so none of them contains D-Bus code. What each service offers is in
[`system/interfaces`](../../system/interfaces).

## Use

A Wi-Fi switch:

```qml
import QtQuick
import Nexus.System
import Nexus.UI

NexusSwitch {
    text: qsTr("Wi-Fi")
    enabled: network.values.WifiAvailable
    checked: network.values.WifiEnabled
    onToggled: network.set("WifiEnabled", checked)

    NexusService {
        id: network

        service: "Network"
    }
}
```

If the change is refused or has no effect, the switch returns to the real state
by itself.

A job with progress:

```qml
import QtQuick
import Nexus.System
import Nexus.UI

Column {
    id: root

    function install(): void {
        updates.call("Install", [], (error, id) => {
            if (error)
                status.text = error.message;
            else
                job.jobId = id;
        });
    }

    NexusService {
        id: updates

        service: "Updates"
    }

    NexusJob {
        id: job

        service: updates
        onFinished: (success, error, message) => {
            status.text = success ? qsTr("Up to date") : message;
        }
    }

    NexusLabel {
        text: job.fraction < 0 ? job.stage : `${job.stage} ${Math.round(job.fraction * 100)} %`
        visible: job.running
    }

    NexusLabel {
        id: status
    }
}
```

### NexusService

| Member | Meaning |
| --- | --- |
| `service` | `Hardware`, `Power`, `Network`, `Bluetooth`, `Audio`, `Updates`, `Flatpak`, `Gaming` or `Recovery` |
| `ready` | The service runs and all properties are loaded |
| `values` | One entry for each D-Bus property, read-only. Empty values (`false`, `0`, `""`, `[]`, `{}`) while not ready. Copy a list before sorting it |
| `set(name, value, callback)` | Changes a property. `callback(error)` is optional |
| `call(method, args, callback)` | Calls a method. `args` is an array. `callback(error, result)` is optional |
| `notified(name, args)` | A D-Bus signal arrived, for example `PairingRequested` |
| `lost()` | The service left the bus, or `service` changed |
| `loadFailed()` | The service did not start or did not tell its state |

`error` is `null` or has `name` and `message`. The names are those of the
contract: `NotAvailable`, `NotAuthorized`, `InvalidArgument`, `NotFound`, `Busy`,
`Cancelled`, `Failed`. `result` is `undefined` if the method returns nothing.
A failure without a callback is written to the log.

### NexusJob

Set `service` and then `jobId`. `running`, `fraction` (0..1, or -1 while
unknown) and `stage` follow the job, and `finished(success, error, message)`
comes exactly once, also if the job ended before its ID was known. If the
service stops or does not run, the job ends with the error `NotAvailable`. Set
`jobId` to an `id` from `values.Jobs` to follow a job that another program
started.

A job that the service does not name within three seconds ends with `NotFound`.
Jobs started through the same `NexusService` are known from the reply. Use that
object for `service`, above all for `Hardware`: it has no list of its jobs, so
another object learns of a job only from its signals.

## Architecture

- `InterfaceDescription` reads the XML files of the contract, which are compiled
  in. A new file there needs no code here. A wrong name, number of arguments or
  type is reported before anything is sent.
- `DBusValues` converts between D-Bus and plain JavaScript values. Numbers that
  do not fit the D-Bus type are refused, not rounded.
- `ServiceValues` is the object behind `values`.
- `NexusService` starts the service on first use, listens before it reads the
  state, and reads it again when the service restarts. Changes that arrive while
  it reads are newer than the answer and win. Signals from any other
  program on the bus are ignored. Calls have no time limit, because they may
  wait for a password; if the service stops, they end with `NotAvailable`.

To use the module, link `nexus-systemplugin` with `nexus_link_qml_plugins`.

## Dependencies

Qt 6.10 or later: Core, Qml and DBus.

## Build and test

`tools/container.sh tools/build-desktop.sh` runs `tst_nexussystem` on a private
bus with a mock service. The test that a call outlives the usual D-Bus limit of
25 seconds is long and runs only with `NEXUS_SLOW_TESTS=1`.

## Known limitations

- Connecting to the bus itself, once for each program, is a short blocking call
  inside Qt. Nothing waits for a service.
- A stopped service is not started again on its own. The next `call` or `set`
  starts it, and so does any other program that uses it.
- Callbacks do not run after their `NexusService` is destroyed.
- Whole numbers above 2^53 lose precision, as always in JavaScript.
- Methods can take the types `b y n q i u x t d s` and `as`. That covers the
  contract, and a test fails if the contract grows beyond it.
