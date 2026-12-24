//! Runs one PackageKit transaction from start to end.

use std::collections::HashMap;
use std::num::NonZeroUsize;

use futures_util::StreamExt;
use nexus_core::{Error, Result};
use tokio_util::sync::CancellationToken;
use zbus::message::Type;
use zbus::proxy::CacheProperties;
use zbus::{Connection, MatchRule, Message, MessageStream, OwnedVariant};

use crate::packagekit::{
    self as pk, FILTER_NONE, FLAG_ONLY_DOWNLOAD, FLAG_ONLY_TRUSTED, PackageKitProxy,
    TransactionProxy,
};

/// Signals that may wait while the service is busy.
const QUEUE: Option<NonZeroUsize> = NonZeroUsize::new(1024);

#[derive(Debug)]
pub enum Request<'a> {
    Refresh,
    GetUpdates,
    /// Only signed packages. There is deliberately no way to ask for others.
    Update {
        package_ids: &'a [String],
        only_download: bool,
    },
}

/// What the running transaction reports.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Progress {
    pub percentage: u32,
    pub status: u32,
    allow_cancel: bool,
}

impl Progress {
    /// Whether `Cancel` is safe now. `AllowCancel` is true from the start, but
    /// by its source packagekitd 1.3.4 aborts if polkit answers after a
    /// cancellation, as `Finished` must not come twice. So the
    /// first status after a possible password dialog has to be there.
    pub fn cancellable(self) -> bool {
        self.allow_cancel && !matches!(self.status, 0 | 31) // unknown, waiting-for-auth
    }
}

/// An entry of the `Packages` signal.
#[derive(Clone, Debug, PartialEq)]
pub struct Package {
    pub info: u32,
    pub id: String,
    pub summary: String,
}

#[derive(Debug, Default)]
pub struct Outcome {
    pub packages: Vec<Package>,
    /// An installed package needs a restart of the computer.
    pub restart: bool,
}

/// Runs `request` and returns when PackageKit has finished it. `interactive`
/// lets polkit ask for a password. Cancelling waits until PackageKit allows
/// it, because stopping dpkg halfway would leave a broken system.
pub async fn run(
    system: &Connection,
    request: Request<'_>,
    interactive: bool,
    cancel: &CancellationToken,
    on_progress: &mut (dyn FnMut(Progress) + Send),
) -> Result<Outcome> {
    let daemon = PackageKitProxy::builder(system)
        .cache_properties(CacheProperties::No)
        .build()
        .await?;
    let bus = zbus::fdo::DBusProxy::new(system).await?;
    let mut owners = bus
        .receive_name_owner_changed_with_args(&[(0, pk::NAME)])
        .await?;
    let path = daemon.create_transaction().await.map_err(pk::call_error)?;
    let owner = bus
        .get_name_owner(pk::NAME.try_into()?)
        .await
        .map_err(|error| pk::call_error(error.into()))?;

    // One stream for all signals keeps their order. It starts before the
    // request, so none is lost.
    let rule = MatchRule::builder()
        .msg_type(Type::Signal)
        .sender(owner.as_str())
        .path(path.as_ref())
        .build()?;
    let mut signals = MessageStream::for_match_rule(rule, system, QUEUE).await?;
    let transaction = TransactionProxy::builder(system)
        .destination(owner.as_str())
        .path(path.as_ref())
        .cache_properties(CacheProperties::No)
        .build()
        .await?;
    transaction
        .set_hints(&hints(interactive, locale().as_deref()))
        .await
        .map_err(pk::call_error)?;
    match request {
        Request::Refresh => transaction.refresh_cache(false).await,
        Request::GetUpdates => transaction.get_updates(FILTER_NONE).await,
        Request::Update {
            package_ids,
            only_download,
        } => {
            let download = if only_download { FLAG_ONLY_DOWNLOAD } else { 0 };
            transaction
                .update_packages(FLAG_ONLY_TRUSTED | download, package_ids)
                .await
        }
    }
    .map_err(pk::call_error)?;

    let mut tracker = Tracker::default();
    let mut cancel_accepted = false;
    // Cancelling was refused and nothing has changed since.
    let mut refused = false;
    loop {
        if cancel.is_cancelled() && !cancel_accepted && tracker.progress.cancellable() && !refused {
            match transaction.cancel().await {
                Ok(()) => cancel_accepted = true,
                // The transaction ends at the same time, and its result tells
                // what happened. Or PackageKit has just begun something that
                // it must not stop, so ask again when it reports a change.
                Err(error) => {
                    tracing::debug!(%error, "PackageKit did not cancel");
                    refused = true;
                }
            }
        }
        let before = tracker.progress;
        tokio::select! {
            signal = signals.next() => {
                let signal = signal.ok_or_else(lost)??;
                if let Some(result) = tracker.handle(&signal)? {
                    return result;
                }
            }
            Some(change) = owners.next() => {
                if change.args()?.new_owner().as_ref().is_none_or(|new| *new != *owner) {
                    return Err(lost());
                }
            }
            () = cancel.cancelled(), if !cancel.is_cancelled() => {}
        }
        if tracker.progress != before {
            refused = false;
            on_progress(tracker.progress);
        }
    }
}

fn lost() -> Error {
    Error::NotAvailable("PackageKit stopped during the work".into())
}

/// There is no `background` hint, although some work runs in the background:
/// PackageKit cancels such transactions as soon as another program needs it.
fn hints(interactive: bool, locale: Option<&str>) -> Vec<String> {
    let mut hints = vec![
        format!("interactive={interactive}"),
        "supports-plural-signals=true".to_owned(),
    ];
    hints.extend(locale.map(|locale| format!("locale={locale}")));
    hints
}

/// The language for messages of PackageKit and of package scripts.
fn locale() -> Option<String> {
    ["LC_ALL", "LC_MESSAGES", "LANG"]
        .iter()
        .filter_map(|name| std::env::var(name).ok())
        .find(|value| !value.is_empty())
        .filter(|value| value.chars().all(|c| c.is_ascii_graphic()))
}

/// Collects what the signals of a transaction say.
#[derive(Debug)]
struct Tracker {
    progress: Progress,
    outcome: Outcome,
    error: Option<(u32, String)>,
}

impl Default for Tracker {
    fn default() -> Self {
        Self {
            progress: Progress {
                percentage: 101,
                status: 0,
                // PackageKit announces only a change of this value.
                allow_cancel: true,
            },
            outcome: Outcome::default(),
            error: None,
        }
    }
}

impl Tracker {
    /// Returns the result once the transaction has finished.
    fn handle(&mut self, signal: &Message) -> Result<Option<Result<Outcome>>> {
        let header = signal.header();
        let body = signal.body();
        let member = header.member().map(|member| member.as_str());
        match member.unwrap_or_default() {
            "PropertiesChanged" => {
                let (_, changed, _): (String, HashMap<String, OwnedVariant>, Vec<String>) =
                    body.deserialize()?;
                let number = |name| changed.get(name).and_then(|v| u32::try_from(&**v).ok());
                if let Some(percentage) = number("Percentage") {
                    self.progress.percentage = percentage;
                }
                if let Some(status) = number("Status") {
                    self.progress.status = status;
                }
                if let Some(allowed) = changed
                    .get("AllowCancel")
                    .and_then(|v| bool::try_from(&**v).ok())
                {
                    self.progress.allow_cancel = allowed;
                }
            }
            "Packages" => {
                let packages: Vec<(u32, String, String)> = body.deserialize()?;
                self.outcome
                    .packages
                    .extend(packages.into_iter().map(package));
            }
            "Package" => self.outcome.packages.push(package(body.deserialize()?)),
            "RequireRestart" => {
                let (restart, _): (u32, String) = body.deserialize()?;
                self.outcome.restart |= pk::is_system_restart(restart);
            }
            "ErrorCode" => self.error = Some(body.deserialize()?),
            "Finished" => {
                let (exit, _): (u32, u32) = body.deserialize()?;
                return Ok(Some(if exit == 1 {
                    Ok(std::mem::take(&mut self.outcome))
                } else {
                    Err(pk::failure(exit, self.error.take()))
                }));
            }
            "Destroy" => return Ok(Some(Err(pk::failure(0, self.error.take())))),
            _ => {}
        }
        Ok(None)
    }
}

/// The upper half of the first number is the severity of an update, which the
/// apt backend sets to the same value as the info in the lower half.
fn package((info, id, summary): (u32, String, String)) -> Package {
    Package {
        info: info & 0xffff,
        id,
        summary,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn cancels_only_when_it_is_safe() {
        let mut progress = Tracker::default().progress;
        assert!(!progress.cancellable(), "nothing is known yet");
        progress.status = 31;
        assert!(!progress.cancellable(), "a password dialog is open");
        progress.status = 8;
        assert!(progress.cancellable());
        progress.allow_cancel = false;
        assert!(!progress.cancellable());
    }

    #[test]
    fn splits_info_and_severity() {
        // What packagekitd 1.3.4 sent for an update from -updates.
        let update = package((393_222, "a;2.0;all;x".into(), String::new()));
        assert_eq!(update.info, 6);
    }

    #[test]
    fn hints_follow_who_asked() {
        assert_eq!(
            hints(true, Some("de_DE.UTF-8")),
            [
                "interactive=true",
                "supports-plural-signals=true",
                "locale=de_DE.UTF-8"
            ]
        );
        assert!(hints(false, None).contains(&"interactive=false".to_owned()));
    }
}
