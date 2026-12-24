//! Searching for devices, shared by several callers.
//!
//! BlueZ sees one search, because all calls come from one connection. It runs
//! while at least one caller wants it. Each caller's wish ends when the caller
//! stops it, leaves the bus or after the time limit.

use std::collections::HashMap;
use std::sync::Arc;

use futures_util::StreamExt;
use nexus_core::{Error, Result};
use tokio::sync::{Mutex, oneshot};
use zbus::fdo::DBusProxy;
use zbus::names::OwnedUniqueName;

use crate::Shared;
use crate::bluez;

#[derive(Debug)]
struct Session {
    id: u64,
    /// Dropping it ends the task that watches the caller.
    _alive: oneshot::Sender<()>,
}

/// The adapter that searches.
#[derive(Clone, Debug, PartialEq, Eq)]
struct Target {
    owner: OwnedUniqueName,
    adapter: String,
}

#[derive(Debug, Default)]
struct Inner {
    next: u64,
    sessions: HashMap<OwnedUniqueName, Session>,
    running: Option<Target>,
}

/// The lock is held during calls to BlueZ, so that start and stop cannot
/// overtake each other.
#[derive(Debug, Default)]
pub struct Discovery {
    inner: Mutex<Inner>,
}

fn target(shared: &Shared) -> Option<Target> {
    let model = shared.model.borrow();
    Some(Target {
        owner: model.owner.clone()?,
        adapter: model.powered_adapter()?.to_owned(),
    })
}

async fn stop_search(shared: &Shared, target: &Target) {
    let result = async {
        bluez::adapter(&shared.system, &target.owner, &target.adapter)
            .await?
            .stop_discovery()
            .await
    }
    .await;
    if let Err(error) = result {
        // Powering off or removing the adapter already stopped it.
        tracing::debug!(%error, "stopping the search failed");
    }
}

/// Starts a search or extends the caller's running one.
pub async fn start(shared: &Arc<Shared>, caller: OwnedUniqueName) -> Result<()> {
    let mut inner = shared.discovery.inner.lock().await;
    if inner.running.is_none() {
        let (owner, adapter) = {
            let model = shared.model.borrow();
            // A powered-off adapter is asked too. BlueZ knows better whether
            // it was turned on a moment ago.
            model
                .owner
                .clone()
                .zip(model.adapter().map(str::to_owned))
                .ok_or_else(crate::no_adapter)?
        };
        let proxy = bluez::adapter(&shared.system, &owner, &adapter)
            .await
            .map_err(bluez::client_error)?;
        match proxy.start_discovery().await {
            // BlueZ still has the search of this connection.
            Err(error) if bluez::is(&error, "InProgress") => {}
            result => result.map_err(bluez::client_error)?,
        }
        inner.running = Some(Target { owner, adapter });
    }
    inner.next += 1;
    let id = inner.next;
    let (alive, ended) = oneshot::channel();
    inner
        .sessions
        .insert(caller.clone(), Session { id, _alive: alive });
    tokio::spawn(watch_caller(shared.clone(), caller, id, ended));
    Ok(())
}

/// Ends the caller's wish. It is no error if there is none, because it may
/// just have ended by itself.
pub async fn stop(shared: &Shared, caller: &OwnedUniqueName) {
    let mut inner = shared.discovery.inner.lock().await;
    inner.sessions.remove(caller);
    finish(shared, &mut inner).await;
}

async fn finish(shared: &Shared, inner: &mut Inner) {
    if inner.sessions.is_empty()
        && let Some(target) = inner.running.take()
    {
        stop_search(shared, &target).await;
    }
}

/// Forgets a search whose adapter is gone, off or no longer the chosen one.
pub async fn refresh(shared: &Shared) {
    let mut inner = shared.discovery.inner.lock().await;
    if inner.running.is_some() && inner.running != target(shared) {
        inner.sessions.clear();
        finish(shared, &mut inner).await;
    }
}

async fn watch_caller(
    shared: Arc<Shared>,
    caller: OwnedUniqueName,
    id: u64,
    ended: oneshot::Receiver<()>,
) {
    tokio::select! {
        _ = ended => return,
        () = tokio::time::sleep(shared.timing.discovery) => {}
        result = gone(&shared, &caller) => {
            if let Err(error) = result {
                tracing::warn!(%error, "cannot watch a caller, so its search ends");
            }
        }
    }
    let mut inner = shared.discovery.inner.lock().await;
    if inner
        .sessions
        .get(&caller)
        .is_some_and(|session| session.id == id)
    {
        inner.sessions.remove(&caller);
        finish(&shared, &mut inner).await;
    }
}

/// Returns when the caller left the bus.
async fn gone(shared: &Shared, caller: &OwnedUniqueName) -> Result<()> {
    let bus = DBusProxy::new(&shared.session)
        .await
        .map_err(Error::from_service)?;
    let mut changes = bus
        .receive_name_owner_changed_with_args(&[(0, caller.as_str())])
        .await
        .map_err(Error::from_service)?;
    // It may have left before the watch was in place.
    if !bus
        .name_has_owner(caller.into())
        .await
        .map_err(|error| Error::from_service(error.into()))?
    {
        return Ok(());
    }
    // Nobody gets a unique name later, so any change means that it left.
    changes.next().await;
    Ok(())
}
