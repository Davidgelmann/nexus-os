# nexus-flatpak

## Purpose

Offers `io.github.davidgelmann.Nexus1.Flatpak` on the session bus: search,
install, update and remove Flatpak applications of the system-wide installation.
The contract is in `system/interfaces`.

## Architecture

| File | Content |
| --- | --- |
| `service.rs` | D-Bus object, state, queue of jobs |
| `installation.rs` | Remotes and installed refs, Flathub |
| `transaction.rs` | Install, update, uninstall, search for updates, catalogue download |
| `catalogue.rs`, `appstream.rs` | AppStream data: cache, search, streaming parser |
| `monitor.rs` | Notices changes by other programs |
| `user_data.rs` | Removes `~/.var/app/<id>` |
| `refs.rs` | Checks refs, IDs and remote names |
| `thread.rs`, `error.rs` | Threads for blocking work, error names |

- libflatpak does the work. It calls Flatpak's system helper, which asks polkit.
  This service has no rights of its own.
- libflatpak blocks, so each call runs on a thread of its own. Jobs run one after
  the other. A waiting job has the stage `waiting`.
- The other stages are `preparing`, `installing`, `updating`, `removing`,
  `deleting data`, `fetching catalogues` and `looking for updates`. The job kinds
  are `refresh`, `install`, `update` and `uninstall`.
- `.changed` and the configuration of the repository are watched. Catalogue files
  are compared with the cache at each search.
- `icon` is the path of an image file, or empty.
- `Installed` has the additional key `endOfLife` (s): why a ref gets no more
  updates, or empty.
- An empty search text gives all applications by name. At most 500 results are
  returned.
- Sign-ins that a remote asks for are refused with `NotAuthorized`.
- `Uninstall` with `deleteData` fails with `Busy` before it removes anything if
  the application runs, or if another branch, the person's own installation or
  another system-wide one (`/etc/flatpak/installations.d`) still uses the data.
  It fails with `Failed`, also before the removal, if one of those installations
  cannot be read or if a link is in the path of the data.
- Cancelling an uninstallation before the stage `deleting data` keeps the data,
  even if the application is already gone.

The binding `libflatpak` 0.7 has some traps, which the code explains: the flag
`TransactionErrorDetails::FATAL` means "not fatal", an empty list of subpaths
means all languages, and some functions crash on values that may be missing
(`connect_end_of_lifed`, `connect_operation_done`, `related_to_ops`).

## Dependencies

Build: `libflatpak-dev`. Runtime: `flatpak`, `libflatpak0`, `polkitd`. Rust
crates besides those of the workspace: `libflatpak`, `quick-xml`, `flate2`,
`libc`.

## Build and test

```sh
cd system
cargo test -p nexus-flatpak
```

The tests build small repositories in temporary folders and install from them.
Each runs in a process of its own whose environment leads Flatpak away from the
real installation. They need `flatpak`, `gpg`, `python3-dbusmock` and
`dbus-daemon`. One test uses the real system helper with a mock of polkit and
runs it as `nobody` if the tests run as root.

## Known limitations

- Only the default system installation is managed. Applications that a person
  installed with `flatpak --user` are not shown.
- `Updates` is empty until the first `Refresh`.
- Runtimes that no application needs any more stay installed. Remove them with
  `flatpak uninstall --unused`.
- A cancelled job ends after two seconds at the latest if it has not begun to
  change anything. If a server is silent, libflatpak can still need up to a
  minute to let go, and the next job waits for that.
- An optional part that fails to install, such as translations, is only logged.
- An application that was renamed is not replaced by its successor. `endOfLife`
  names it.
