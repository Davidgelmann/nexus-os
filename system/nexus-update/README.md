# nexus-update

## Purpose

Offers `io.github.davidgelmann.Nexus1.Updates` on the session bus: the list of
system updates, a check for new ones, their installation now or during the next
restart, and whether a restart is needed. PackageKit does the work.
`system/interfaces/io.github.davidgelmann.Nexus1.Updates.xml` is the contract.

## Architecture

| File | Content |
| --- | --- |
| `src/service.rs` | The D-Bus object, its state, the watches and the jobs |
| `src/transaction.rs` | Runs one PackageKit transaction from start to end |
| `src/packagekit.rs` | PackageKit's D-Bus interfaces, numbers and errors |
| `src/apt.rs` | Asks apt for security updates and for missing downloads |
| `src/wish.rs` | Remembers that the user wants an offline update |
| `src/reboot.rs` | Watches `/run/reboot-required` with inotify |

- **State:** signals of PackageKit cause a new look at the updates. Signals that
  come together cause one look. Nothing polls.
- **Availability:** PackageKit ends after five idle minutes and starts on demand.
  `Available` stays true as long as the bus can start it. After a crash the
  service asks again. If that fails too, `Available` becomes false, the lists
  become empty, and more attempts follow after ten seconds up to five minutes.
  `Check` is allowed even then and tries to start PackageKit.
- **Jobs:** `check`, `install` and `prepare-offline`, one at a time. A job can be
  cancelled only while PackageKit allows it, never while dpkg works. It also
  waits for an open password dialog: according to its source, `packagekitd`
  1.3.4 aborts when polkit answers for a cancelled transaction. If PackageKit
  refuses a cancellation, the service asks again at the next change.
- **Results:** the apt backend can report success without having done anything.
  `Install` therefore reads the list again and fails if a requested package is
  still in it, or if the list cannot be read. `PrepareOffline` asks
  `apt-get --print-uris install` which archives are still missing, before it
  triggers the update. That command changes nothing.
- **Trust:** every installation and download has the only-trusted flag. No code
  path leaves it out. An unsigned package fails the whole job with a message.
- **Kinds:** Ubuntu publishes a security fix in `-security` and in `-updates`.
  PackageKit's apt backend looks at the first archive only and reports a bug
  fix. The service therefore asks `apt-cache policy` for all archives of all
  versions newer than the installed one.
- **New dependencies** of updates are not listed and not requested. apt adds them
  and marks them as installed automatically, so it can remove them later.
- **Offline updates:** `PrepareOffline` downloads the updates and then triggers
  them with the action `reboot`. PackageKit drops the prepared updates each time
  the package lists or the installed packages change, also after the daily
  `apt update`. The service then prepares them again without asking for a
  password. Repeated attempts wait from one minute up to one hour. It gives up if
  there is nothing left to install, if the job is cancelled or not authorized, or
  if a package is not signed. It does not do this after `CancelOffline` or when
  another program cancelled the update.
- **The wish for an offline update** is the file
  `$XDG_STATE_HOME/nexus-os/keep-offline-updates`, by default in
  `~/.local/state`. So it outlasts a restart of the service. It is gone after
  `CancelOffline`, after `Install`, and when PackageKit's report about an
  installation during the start is newer than the file.

### Automatic checks

Recommendation: this service should not check by itself. Ubuntu already has a
complete mechanism, and a second one would compete for the same apt lock.

- `apt-daily.timer` runs `apt update` twice a day at random times and catches up
  after the computer was off. It does this only if
  `APT::Periodic::Update-Package-Lists` is `1`.
- `apt-daily-upgrade.timer` runs `unattended-upgrades` once a day if
  `APT::Periodic::Unattended-Upgrade` is `1`. Its default is to install
  security updates only.

How they work together:

1. NEXUS OS installs `unattended-upgrades` and sets both values to `1`. Security
   fixes then arrive without the user, all other updates wait for the user.
2. After each `apt update` and each dpkg run, apt's hook
   `/etc/apt/apt.conf.d/20packagekit` calls `StateHasChanged`. PackageKit sends
   `UpdatesChanged` two seconds later, and this service shows the new list.
3. Prepared offline updates are lost at that moment and prepared again, as
   described above. What `unattended-upgrades` has installed is then left out.
4. A setting for automatic updates should change the two `APT::Periodic` values
   through a privileged service. It should not add a timer here.

`LastChecked` comes from PackageKit's own history. It does not include
`apt update` by the timer or in a terminal, so it can be older than the lists.

## Dependencies

Runtime packages: `packagekit`, `polkitd` and `apt`. `update-notifier-common` or
`unattended-upgrades` creates `/run/reboot-required` when a kernel is installed.
Without either, a new kernel does not set `RebootRequired`. Crates outside the
workspace list: `inotify`.

## Build and test

Run these in the development container, in `system/`:

```sh
cargo test -p nexus-update
cargo clippy -p nexus-update --all-targets --no-deps -- -D warnings
```

`tests/updates.rs` uses private buses and a PackageKit written for the tests
(`tests/support/packagekit.rs`), which follows the rules of the real daemon.

The test with the real `packagekitd`, `polkitd` and apt installs packages. It
needs its own container, which is deleted afterwards. From the repository root,
with the image name from `docker images`:

```sh
tools/container.sh env CARGO_TARGET_DIR=/workspace/build/cargo \
    cargo test --manifest-path system/Cargo.toml -p nexus-update \
    --test real_packagekitd --no-run
docker run --rm -v "$PWD:/workspace:ro" nexus-os-dev:TAG \
    /workspace/system/nexus-update/tests/real-packagekitd.sh \
    /workspace/build/cargo/debug/deps/real_packagekitd-HASH
```

It builds a small signed repository and checks refused authorization, refused
unsigned packages, offline updates up to `pk-offline-update`, and installing now.
The last part cancels a check, then installs the current Ubuntu updates.

## Known limitations

- If another program deletes PackageKit's report about an offline update before
  this service starts, the service cannot tell that the update is done. It then
  prepares the updates that have appeared since.
- The check for missing archives exists for the apt backend only.
- An update that needs other packages removed is not announced as such. The
  contract has no place for it.
- One unsigned update blocks the installation of all, because the contract has
  only one method for all updates.
- Questions of packages (debconf) get their default answers. Changed
  configuration files follow PackageKit's own handling.
- PackageKit reports success for a check if a server cannot be reached for a
  moment and apt keeps the old lists.
- PackageKit's own `pk-offline-update` installs the prepared packages during the
  restart. It does not set the only-trusted flag. The packages were verified when
  this service downloaded them.
- `RebootRequired` from a PackageKit signal is forgotten when the service ends.
  The file remains.
