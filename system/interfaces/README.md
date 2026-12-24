# D-Bus interfaces

These files are the contract between the NEXUS services and everything that
shows them: the shell, the applications and tests. A test compares them with
what the running services report, so change both together.

| Bus | Name | Objects |
| --- | --- | --- |
| Session | `io.github.davidgelmann.Nexus1` | `/io/github/davidgelmann/Nexus1/` + `Hardware`, `Power`, `Network`, `Bluetooth`, `Audio`, `Updates`, `Flatpak` |
| System | `io.github.davidgelmann.NexusRecovery1` | `/io/github/davidgelmann/NexusRecovery1` |

Each object has the interface named after it, for example
`io.github.davidgelmann.Nexus1.Power`. Both services start on first use.

## Conventions

- State is in properties and announced with `PropertiesChanged`. Do not poll.
- Lists are `aa{sv}`. The comment above each property lists the keys and their
  types. Services may add keys, so ignore unknown ones. Keys are always present.
- If the service below is missing (no Bluetooth adapter, NetworkManager not
  running), `Available` is false, lists are empty and methods return
  `NotAvailable`. The object stays, and `Available` changes when it returns.
- Work that takes long returns a job ID at once. `JobProgress` and exactly one
  `JobFinished` follow. The signals can arrive before the method's reply.
- Errors are `io.github.davidgelmann.Nexus1.Error.` + `NotAvailable`,
  `NotAuthorized`, `InvalidArgument`, `NotFound`, `Busy`, `Cancelled` or
  `Failed`. The message is in English and meant for logs and details.
- The `1` in the names is the version. Within it, only additions are allowed.
