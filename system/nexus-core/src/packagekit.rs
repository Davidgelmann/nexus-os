//! Installs packages through PackageKit, which asks for authorization.
//!
//! Every action is a transaction object that reports with signals and ends
//! with `Finished`. The numbers here are positions in the enumerations of
//! PackageKit's `pk-enum.h`. Flags and filters are bit fields of `1 << position`.

use std::num::NonZeroUsize;

use futures_util::StreamExt;
use tokio_util::sync::CancellationToken;
use zbus::fdo::DBusProxy;
use zbus::names::{OwnedUniqueName, UniqueName};
use zbus::{Connection, MatchRule, Message, MessageStream, OwnedObjectPath};

use crate::{Dict, Error, Result};

const NAME: &str = "org.freedesktop.PackageKit";
const TRANSACTION: &str = "org.freedesktop.PackageKit.Transaction";

/// Rejects packages without a valid signature, also for administrators.
/// PackageKit then asks for the "install signed package" authorization.
const ONLY_TRUSTED: u64 = 1 << 1;
/// Signals that may wait while the service is busy.
const QUEUE: Option<NonZeroUsize> = NonZeroUsize::new(1024);

/// All packages, also those for other processor architectures.
const FILTER_NONE: u64 = 1 << 1;
/// Leaves out packages for other processor architectures.
const FILTER_ARCH: u64 = 1 << 18;

const INFO_INSTALLED: u32 = 1;
const INFO_AVAILABLE: u32 = 2;
const EXIT_SUCCESS: u32 = 1;
const EXIT_CANCELLED: u32 = 3;
const EXIT_CANCELLED_PRIORITY: u32 = 9;

#[zbus::proxy(
    interface = "org.freedesktop.PackageKit",
    default_service = "org.freedesktop.PackageKit",
    default_path = "/org/freedesktop/PackageKit"
)]
trait PackageKit {
    fn create_transaction(&self) -> zbus::Result<OwnedObjectPath>;
}

#[zbus::proxy(interface = "org.freedesktop.PackageKit.Transaction")]
trait Transaction {
    fn set_hints(&self, hints: &[String]) -> zbus::Result<()>;
    fn resolve(&self, filter: u64, packages: &[String]) -> zbus::Result<()>;
    #[zbus(allow_interactive_auth)]
    fn install_packages(&self, flags: u64, package_ids: &[String]) -> zbus::Result<()>;
    fn cancel(&self) -> zbus::Result<()>;
}

/// What a transaction does.
enum Action<'a> {
    Resolve { filter: u64, names: &'a [String] },
    Install(&'a [String]),
}

/// A package that a transaction found.
#[derive(Debug)]
struct Found {
    info: u32,
    id: String,
}

/// Whether Debian policy allows this name. It also keeps out options and the
/// separators of PackageKit's package IDs.
pub fn is_package_name(name: &str) -> bool {
    let allowed =
        |byte: &u8| byte.is_ascii_lowercase() || byte.is_ascii_digit() || b"+-.".contains(byte);
    (2..=128).contains(&name.len())
        && name.as_bytes()[0].is_ascii_alphanumeric()
        && name.as_bytes().iter().all(allowed)
}

/// Splits `name:architecture`. Without an architecture it is that of the system.
fn split(package: &str) -> (&str, Option<&str>) {
    match package.split_once(':') {
        Some((name, architecture)) => (name, Some(architecture)),
        None => (package, None),
    }
}

/// Installs the packages with everything they depend on, in one transaction.
/// Packages that are installed already stay as they are. A name can carry its
/// architecture, such as `libvulkan1:i386`. After a cancellation this waits
/// until PackageKit allows it: stopping dpkg halfway would leave a broken
/// system.
pub async fn install(
    system: &Connection,
    packages: &[String],
    cancel: &CancellationToken,
    mut progress: impl FnMut(f64, &str),
) -> Result<()> {
    progress(-1.0, "preparing");
    let ids = missing(system, packages, cancel).await?;
    if ids.is_empty() {
        return Ok(());
    }
    run(system, Action::Install(&ids), cancel, &mut progress).await?;
    // The apt backend reports some of its failures as success, so look again.
    // The packages are there now, so a cancellation comes too late.
    if missing(system, packages, &CancellationToken::new())
        .await?
        .is_empty()
    {
        Ok(())
    } else {
        Err(Error::Failed(
            "PackageKit reported success but did not install the packages".into(),
        ))
    }
}

/// The IDs of the packages that still have to be installed.
async fn missing(
    system: &Connection,
    packages: &[String],
    cancel: &CancellationToken,
) -> Result<Vec<String>> {
    // The filter would also leave out what names a foreign architecture, and
    // without it a plain name finds the packages of every architecture.
    let (foreign, native): (Vec<_>, Vec<_>) = packages
        .iter()
        .cloned()
        .partition(|package| split(package).1.is_some());
    let mut ids = Vec::new();
    for (filter, names) in [(FILTER_ARCH, &native), (FILTER_NONE, &foreign)] {
        if names.is_empty() {
            continue;
        }
        if cancel.is_cancelled() {
            return Err(cancelled());
        }
        let action = Action::Resolve { filter, names };
        let found = run(system, action, cancel, &mut |_, _| {}).await?;
        ids.extend(select(names, &found)?);
    }
    if cancel.is_cancelled() {
        return Err(cancelled());
    }
    Ok(ids)
}

fn select(packages: &[String], found: &[Found]) -> Result<Vec<String>> {
    let mut ids = Vec::new();
    for package in packages {
        let (name, architecture) = split(package);
        let with = |info| {
            found.iter().find(|found| {
                // An ID is `name;version;architecture;origin`.
                let mut parts = found.id.split(';');
                found.info == info
                    && parts.next() == Some(name)
                    && architecture.is_none_or(|wanted| parts.nth(1) == Some(wanted))
            })
        };
        if with(INFO_INSTALLED).is_some() {
            continue;
        }
        let available = with(INFO_AVAILABLE)
            .ok_or_else(|| Error::NotFound(format!("PackageKit does not know {package}")))?;
        ids.push(available.id.clone());
    }
    Ok(ids)
}

/// Runs one transaction to its end.
async fn run(
    system: &Connection,
    action: Action<'_>,
    cancel: &CancellationToken,
    progress: &mut impl FnMut(f64, &str),
) -> Result<Vec<Found>> {
    let path = PackageKitProxy::new(system)
        .await
        .map_err(from_packagekit)?
        .create_transaction()
        .await
        .map_err(from_packagekit)?;
    // The unique name ties everything to this instance of PackageKit, so that
    // neither another program nor a restarted PackageKit can answer.
    let bus = DBusProxy::new(system).await.map_err(from_packagekit)?;
    let owner = bus
        .get_name_owner(NAME.try_into().map_err(internal)?)
        .await
        .map_err(|_| vanished())?;

    let rule = MatchRule::builder()
        .msg_type(zbus::message::Type::Signal)
        .sender(UniqueName::from(owner.clone()))
        .path(path.clone())
        .build()
        .map_err(internal)?;
    let mut signals = MessageStream::for_match_rule(rule, system, QUEUE)
        .await
        .map_err(from_packagekit)?;
    let mut gone = bus
        .receive_name_owner_changed_with_args(&[(0, owner.as_str()), (2, "")])
        .await
        .map_err(from_packagekit)?;

    let transaction = transaction(system, owner, path).await?;
    let call = start(&transaction, &action);
    tokio::pin!(call);
    let mut started = false;
    let mut state = State::default();
    let mut cancel_accepted = false;
    // Cancelling was refused, and nothing has changed since.
    let mut refused = false;
    loop {
        if started && cancel.is_cancelled() && !cancel_accepted && !refused && state.cancellable() {
            match transaction.cancel().await {
                Ok(()) => cancel_accepted = true,
                // It ends just now, or PackageKit does something that it must
                // not stop. Ask again when it reports a change.
                Err(error) => {
                    tracing::debug!(%error, "PackageKit did not cancel");
                    refused = true;
                }
            }
        }
        tokio::select! {
            // Signals can come before the reply, so both are read at once.
            result = &mut call, if !started => {
                result.map_err(from_packagekit)?;
                started = true;
            }
            signal = signals.next() => {
                let message = signal.ok_or_else(vanished)?.map_err(from_packagekit)?;
                let before = (state.status, state.busy);
                if let Some(result) = state.handle(&message, progress) {
                    return result.map(|()| state.found);
                }
                refused &= before == (state.status, state.busy);
            }
            _ = gone.next() => return Err(vanished()),
            () = cancel.cancelled(), if !cancel.is_cancelled() => {}
        }
    }
}

async fn transaction(
    system: &Connection,
    owner: OwnedUniqueName,
    path: OwnedObjectPath,
) -> Result<TransactionProxy<'static>> {
    TransactionProxy::builder(system)
        .destination(owner)
        .path(path)
        .cache_properties(zbus::proxy::CacheProperties::No)
        .build()
        .await
        .map_err(from_packagekit)
}

async fn start(transaction: &TransactionProxy<'_>, action: &Action<'_>) -> zbus::Result<()> {
    let mut hints = vec![
        // Without this PackageKit refuses at once instead of asking for a
        // password. The flag of the D-Bus message is not enough for it.
        "interactive=true".to_owned(),
        "background=false".to_owned(),
        "supports-plural-signals=true".to_owned(),
    ];
    if let Some(locale) = locale() {
        hints.push(format!("locale={locale}"));
    }
    transaction.set_hints(&hints).await?;
    match action {
        Action::Resolve { filter, names } => transaction.resolve(*filter, names).await,
        Action::Install(ids) => transaction.install_packages(ONLY_TRUSTED, ids).await,
    }
}

/// The user's language, for questions and messages of packages.
fn locale() -> Option<String> {
    ["LC_ALL", "LC_MESSAGES", "LANG"]
        .iter()
        .find_map(|name| std::env::var(name).ok().filter(|value| !value.is_empty()))
}

#[derive(Default)]
struct State {
    found: Vec<Found>,
    error: Option<(u32, String)>,
    fraction: Option<f64>,
    stage: Option<&'static str>,
    status: u32,
    /// PackageKit does something that it must not stop.
    busy: bool,
}

impl State {
    /// Whether `Cancel` is safe now. PackageKit 1.3.4 aborts if polkit answers
    /// after a cancellation, so the first status after a possible password
    /// dialog has to be there. nexus-update does the same.
    fn cancellable(&self) -> bool {
        !self.busy && !matches!(self.status, 0 | 31) // unknown, waiting-for-auth
    }

    /// Takes in one signal. Returns the result once the transaction ended.
    fn handle(
        &mut self,
        message: &Message,
        progress: &mut impl FnMut(f64, &str),
    ) -> Option<Result<()>> {
        let header = message.header();
        let body = message.body();
        let interface = header.interface().map(|name| name.as_str());
        let member = header.member().map(|name| name.as_str())?;
        match (interface?, member) {
            (TRANSACTION, "Package") => {
                let (info, id, _) = body.deserialize::<(u32, String, String)>().ok()?;
                self.add(info, id);
            }
            (TRANSACTION, "Packages") => {
                let packages = body.deserialize::<Vec<(u32, String, String)>>().ok()?;
                for (info, id, _) in packages {
                    self.add(info, id);
                }
            }
            (TRANSACTION, "ErrorCode") => {
                self.error = body.deserialize().ok();
            }
            (TRANSACTION, "Finished") => {
                let exit = body.deserialize::<(u32, u32)>().map_or(0, |(exit, _)| exit);
                return Some(self.result(exit));
            }
            // The object went away without a result.
            (TRANSACTION, "Destroy") => return Some(Err(vanished())),
            ("org.freedesktop.DBus.Properties", "PropertiesChanged") => {
                let (_, changed, _) = body.deserialize::<(String, Dict, Vec<String>)>().ok()?;
                let number = |name: &str| {
                    changed
                        .get(name)
                        .and_then(|value| u32::try_from(value).ok())
                };
                if let Some(percentage) = number("Percentage") {
                    // 101 stands for "unknown".
                    self.fraction = (percentage <= 100).then(|| f64::from(percentage) / 100.0);
                }
                if let Some(status) = number("Status") {
                    self.status = status;
                    self.stage = stage(status).or(self.stage);
                }
                if let Some(allowed) = changed
                    .get("AllowCancel")
                    .and_then(|value| bool::try_from(value).ok())
                {
                    self.busy = !allowed;
                }
                if let Some(stage) = self.stage {
                    progress(self.fraction.unwrap_or(-1.0), stage);
                }
            }
            _ => {}
        }
        None
    }

    fn add(&mut self, info: u32, id: String) {
        // The upper half holds the severity of an update.
        let info = info & 0xffff;
        if id.split(';').next().is_some_and(is_package_name) {
            self.found.push(Found { info, id });
        }
    }

    fn result(&mut self, exit: u32) -> Result<()> {
        let (code, text) = match (exit, self.error.take()) {
            (EXIT_SUCCESS, _) => return Ok(()),
            (_, error) => error.unwrap_or_default(),
        };
        let text = |fallback: &str| {
            if text.is_empty() {
                fallback.to_owned()
            } else {
                text.clone()
            }
        };
        // nexus-update reads the numbers in the same way.
        Err(match (exit, code) {
            // The package came in since it was looked up.
            (_, 9 | 41) => return Ok(()),
            // cannot-get-lock, cancelled-priority, lock-required. PackageKit
            // stopped the work for another program, not for the user.
            (_, 26 | 65 | 67) | (EXIT_CANCELLED_PRIORITY, _) => {
                Error::Busy(text("another program is changing packages right now"))
            }
            // The text only lists the interrupted downloads.
            (EXIT_CANCELLED, _) | (_, 17) => cancelled(),
            (_, 8) => Error::NotFound(text("the package is not available")),
            (_, 48) => Error::NotAuthorized(text("the request was not authorized")),
            _ => Error::Failed(text(&format!("PackageKit stopped with exit code {exit}"))),
        })
    }
}

/// Reduces PackageKit's many states to the stages that the job reports.
/// `None` keeps the stage before.
fn stage(status: u32) -> Option<&'static str> {
    Some(match status {
        1 | 30 => "waiting",
        31 => "authorizing",
        8 | 20..=25 => "downloading",
        9..=11 | 16 | 35 | 36 => "installing",
        2..=5 | 13..=15 | 27 => "preparing",
        _ => return None,
    })
}

fn cancelled() -> Error {
    Error::Cancelled("the installation was cancelled".into())
}

fn vanished() -> Error {
    Error::NotAvailable("PackageKit stopped before it was done".into())
}

fn internal(error: impl Into<zbus::Error>) -> Error {
    Error::Failed(error.into().to_string())
}

/// Like [`Error::from_service`]. PackageKit has its own name for a refused
/// authorization.
fn from_packagekit(error: zbus::Error) -> Error {
    match &error {
        zbus::Error::MethodError(name, text, _)
            if name.as_str().starts_with(NAME) && name.as_str().ends_with(".RefusedByPolicy") =>
        {
            Error::NotAuthorized(text.clone().unwrap_or_default())
        }
        _ => Error::from_service(error),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn found(info: u32, id: &str) -> Found {
        Found {
            info,
            id: id.into(),
        }
    }

    #[test]
    fn selects_what_is_missing() {
        let packages = ["one", "two"].map(str::to_owned);
        let found = [
            found(INFO_INSTALLED, "one;1;amd64;installed:ubuntu"),
            found(INFO_AVAILABLE, "one;2;amd64;ubuntu"),
            found(INFO_AVAILABLE, "two-extra;1;all;ubuntu"),
            found(INFO_AVAILABLE, "two;1;all;ubuntu"),
        ];
        assert_eq!(select(&packages, &found).unwrap(), ["two;1;all;ubuntu"]);
        assert!(matches!(
            select(&packages, &found[..3]),
            Err(Error::NotFound(_))
        ));
    }

    #[test]
    fn selects_the_architecture() {
        let packages = ["one:i386", "two:i386"].map(str::to_owned);
        let found = [
            found(INFO_INSTALLED, "one;1;amd64;installed:ubuntu"),
            found(INFO_AVAILABLE, "one;1;amd64;ubuntu"),
            found(INFO_AVAILABLE, "one;1;i386;ubuntu"),
            found(INFO_INSTALLED, "two;1;i386;installed:ubuntu"),
        ];
        assert_eq!(select(&packages, &found).unwrap(), ["one;1;i386;ubuntu"]);
        assert!(matches!(
            select(&packages, &found[..2]),
            Err(Error::NotFound(_))
        ));
    }

    #[test]
    fn cancels_only_when_it_is_safe() {
        let state = |status, busy| State {
            status,
            busy,
            ..State::default()
        };
        assert!(!State::default().cancellable(), "nothing is known yet");
        assert!(!state(31, false).cancellable(), "a password dialog is open");
        assert!(!state(9, true).cancellable());
        assert!(state(8, false).cancellable());
    }

    #[test]
    fn maps_results() {
        let end = |exit, error: Option<(u32, &str)>| {
            State {
                error: error.map(|(code, text)| (code, text.to_owned())),
                ..State::default()
            }
            .result(exit)
        };
        assert_eq!(end(EXIT_SUCCESS, None), Ok(()));
        assert!(matches!(
            end(2, Some((48, ""))),
            Err(Error::NotAuthorized(_))
        ));
        assert!(matches!(end(2, Some((26, ""))), Err(Error::Busy(_))));
        for exit in [2, EXIT_CANCELLED, EXIT_CANCELLED_PRIORITY] {
            assert!(matches!(end(exit, Some((65, ""))), Err(Error::Busy(_))));
        }
        assert!(matches!(
            end(EXIT_CANCELLED, Some((17, ""))),
            Err(Error::Cancelled(_))
        ));
        assert_eq!(end(2, Some((9, ""))), Ok(()));
        assert!(matches!(end(2, Some((31, ""))), Err(Error::Failed(_))));
        assert!(matches!(
            end(EXIT_CANCELLED, None),
            Err(Error::Cancelled(_))
        ));
        assert!(matches!(end(0, None), Err(Error::Failed(_))));
    }

    #[test]
    fn checks_package_names() {
        for good in ["nvidia-driver-580", "g++-15", "libc6"] {
            assert!(is_package_name(good), "{good}");
        }
        for bad in [
            "",
            "a",
            "-y",
            "a1:i386",
            "a;1;amd64;",
            "../x",
            "Name",
            "a b",
            "ä1",
        ] {
            assert!(!is_package_name(bad), "{bad}");
        }
    }
}
