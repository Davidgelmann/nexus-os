//! Keeps the state equal to what a system service reports.
//!
//! Every signal of a service only wakes its loop, which then reads everything
//! again. That is one path for start, change and restart, and a burst of
//! signals costs one read.

use std::sync::Arc;
use std::time::Duration;

use futures_util::{FutureExt, StreamExt};
use nexus_core::Result;
use tokio::sync::{Notify, mpsc};
use zbus::fdo::DBusProxy;
use zbus::message::Type;
use zbus::names::BusName;
use zbus::{Connection, MatchRule, MessageStream};

use crate::state::{Shared, Snapshot};

/// How long a burst of signals may go on before the state is read again.
const SETTLE: Duration = Duration::from_millis(50);
/// Waiting time after a service that is there gave an error.
const FIRST_RETRY: Duration = Duration::from_millis(500);
const LAST_RETRY: Duration = Duration::from_secs(30);

/// A service on the system bus.
pub trait Source: Send + Sync + 'static {
    /// Its bus name.
    const NAME: &'static str;
    /// Its signals come from this path or below.
    const PATH: &'static str;
    type Data: Send;

    fn load(system: &Connection) -> impl Future<Output = Result<Self::Data>> + Send;

    /// `None`: the service is missing.
    fn apply(snapshot: &mut Snapshot, data: Option<Self::Data>);
}

/// Follows `S` until the program ends. Drops `ready` after the first read.
/// `also` is woken by the same signals.
pub fn follow<S: Source>(
    system: &Connection,
    shared: &Arc<Shared>,
    ready: mpsc::Sender<()>,
    also: &Arc<Notify>,
) {
    let (system, shared, also) = (system.clone(), shared.clone(), also.clone());
    tokio::spawn(async move {
        let wake = Arc::new(Notify::new());
        // The rules come before the first read, so that no change is lost.
        for rule in [owner_rule(S::NAME), signal_rule(S::NAME, S::PATH)] {
            let wakes = vec![wake.clone(), also.clone()];
            if let Err(error) = forward(&system, rule, wakes).await {
                tracing::error!(%error, service = S::NAME, "cannot watch");
            }
        }
        run::<S>(&system, &shared, &wake, ready).await;
    });
}

async fn run<S: Source>(
    system: &Connection,
    shared: &Shared,
    wake: &Notify,
    ready: mpsc::Sender<()>,
) {
    // The first read may start the service. Later ones must not, or nobody
    // could stop it.
    let mut data = read::<S>(system).await;
    let mut ready = Some(ready);
    let mut retry = FIRST_RETRY;
    loop {
        let missing = data.is_none();
        shared.update(|snapshot| S::apply(snapshot, data)).await;
        ready.take();
        if missing && has_owner(system, S::NAME).await {
            // It runs but gave an error, for example because it still starts.
            // It may send no signal when it is done.
            let _ = tokio::time::timeout(retry, wake.notified()).await;
            retry = LAST_RETRY.min(retry * 2);
        } else {
            wake.notified().await;
            retry = FIRST_RETRY;
        }
        settle(wake).await;
        data = if has_owner(system, S::NAME).await {
            read::<S>(system).await
        } else {
            None
        };
    }
}

async fn read<S: Source>(system: &Connection) -> Option<S::Data> {
    match S::load(system).await {
        Ok(data) => Some(data),
        Err(error) => {
            tracing::warn!(%error, service = S::NAME, "cannot read the state");
            None
        }
    }
}

/// Waits for the end of a burst and forgets the wake-ups that belong to it.
pub async fn settle(wake: &Notify) {
    tokio::time::sleep(SETTLE).await;
    let _ = wake.notified().now_or_never();
}

async fn has_owner(system: &Connection, name: &'static str) -> bool {
    let Ok(name) = BusName::try_from(name) else {
        return false;
    };
    match DBusProxy::new(system).await {
        Ok(bus) => bus.name_has_owner(name).await.unwrap_or(false),
        Err(_) => false,
    }
}

fn owner_rule(name: &'static str) -> zbus::Result<MatchRule<'static>> {
    MatchRule::builder()
        .msg_type(Type::Signal)
        .sender("org.freedesktop.DBus")
        .interface("org.freedesktop.DBus")
        .member("NameOwnerChanged")
        .add_arg(name)
        .build()
}

fn signal_rule(name: &'static str, path: &'static str) -> zbus::Result<MatchRule<'static>> {
    MatchRule::builder()
        .msg_type(Type::Signal)
        .sender(name)
        .path_namespace(path)
        .build()
}

/// Turns signals into wake-ups in a task of its own. zbus stops reading the
/// connection when nobody empties a stream, so the loop that waits for replies
/// must not be the one that does it.
async fn forward(
    system: &Connection,
    rule: zbus::Result<MatchRule<'static>>,
    wakes: Vec<Arc<Notify>>,
) -> zbus::Result<()> {
    let mut signals = MessageStream::for_match_rule(rule?, system, None).await?;
    tokio::spawn(async move {
        while signals.next().await.is_some() {
            for wake in &wakes {
                wake.notify_one();
            }
        }
    });
    Ok(())
}
