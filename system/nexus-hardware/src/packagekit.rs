//! Installs packages through PackageKit, which asks for authorization.
//!
//! Every action is a transaction object that reports with signals and ends
//! with `Finished`. The numbers here are positions in the enumerations of
//! PackageKit's `pk-enum.h`. Flags and filters are bit fields of `1 << position`.

use futures_util::StreamExt;
use nexus_core::{Dict, Error, Result};
use zbus::fdo::DBusProxy;
use zbus::names::{OwnedUniqueName, UniqueName};
use zbus::{Connection, MatchRule, Message, MessageStream, OwnedObjectPath};

use crate::drivers::is_package_name;

const NAME: &str = "org.freedesktop.PackageKit";
const TRANSACTION: &str = "org.freedesktop.PackageKit.Transaction";

/// Rejects packages without a valid signature, also for administrators.
/// PackageKit then asks for the "install signed package" authorization.
const ONLY_TRUSTED: u64 = 1 << 1;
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
}

/// What a transaction does.
enum Action<'a> {
    Resolve(&'a [String]),
    Install(&'a [String]),
}

/// A package that a transaction found.
#[derive(Debug)]
struct Found {
    info: u32,
    id: String,
}

/// Installs the packages with everything they depend on, in one transaction.
/// Packages that are installed already stay as they are.
pub async fn install(
    system: &Connection,
    packages: &[String],
    mut progress: impl FnMut(f64, &str),
) -> Result<()> {
    progress(-1.0, "preparing");
    let found = run(system, Action::Resolve(packages), &mut |_, _| {}).await?;
    let ids = select(packages, &found)?;
    if ids.is_empty() {
        return Ok(());
    }
    run(system, Action::Install(&ids), &mut progress).await?;
    // The apt backend reports some of its failures as success, so look again.
    let found = run(system, Action::Resolve(packages), &mut |_, _| {}).await?;
    if select(packages, &found)?.is_empty() {
        Ok(())
    } else {
        Err(Error::Failed(
            "PackageKit reported success but did not install the packages".into(),
        ))
    }
}

/// The IDs of the packages that still have to be installed.
fn select(packages: &[String], found: &[Found]) -> Result<Vec<String>> {
    let mut ids = Vec::new();
    for package in packages {
        // An ID is `name;version;architecture;origin`.
        let with = |info| {
            found
                .iter()
                .find(|found| found.info == info && found.id.split(';').next() == Some(package))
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
    let mut signals = MessageStream::for_match_rule(rule, system, None)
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
    loop {
        tokio::select! {
            // Signals can come before the reply, so both are read at once.
            result = &mut call, if !started => {
                result.map_err(from_packagekit)?;
                started = true;
            }
            signal = signals.next() => {
                let message = signal.ok_or_else(vanished)?.map_err(from_packagekit)?;
                if let Some(result) = state.handle(&message, progress) {
                    return result.map(|()| state.found);
                }
            }
            _ = gone.next() => return Err(vanished()),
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
        Action::Resolve(names) => transaction.resolve(FILTER_ARCH, names).await,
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
}

impl State {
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
                if let Some(stage) = number("Status").and_then(stage) {
                    self.stage = Some(stage);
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
            (EXIT_CANCELLED, _) | (_, 17) => {
                Error::Cancelled(text("the installation was cancelled"))
            }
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
}
