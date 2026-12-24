//! Bluetooth adapters, pairing and devices through BlueZ.

mod address;
mod agent;
mod bluez;
mod discovery;
mod model;
mod pairings;
mod prompts;
mod service;
mod watcher;

use std::sync::Arc;
use std::time::Duration;

use nexus_core::{Context, Error, Result};
use tokio::sync::{Notify, watch};
use zbus::Connection;
use zbus::object_server::SignalEmitter;

use crate::discovery::Discovery;
use crate::model::{Model, State};
use crate::pairings::Pairings;
use crate::prompts::Prompts;

/// Time limits. Tests use shorter ones.
#[derive(Clone, Copy, Debug)]
pub struct Timing {
    /// How long one caller's search runs.
    pub discovery: Duration,
    /// How long the person has to answer. BlueZ 5.85 itself waits 60 seconds.
    pub answer: Duration,
    /// The shortest time between two announcements of properties.
    pub pause: Duration,
    /// The wait after the first failure to reach BlueZ. It doubles each time.
    pub retry: Duration,
}

impl Timing {
    /// The wait after this many failures in a row, at most 64 times `retry`.
    fn backoff(&self, failures: u32) -> Duration {
        self.retry * 2u32.pow(failures.saturating_sub(1).min(6))
    }
}

impl Default for Timing {
    fn default() -> Self {
        Self {
            discovery: Duration::from_secs(120),
            answer: Duration::from_secs(55),
            pause: Duration::from_millis(200),
            retry: Duration::from_secs(1),
        }
    }
}

/// What the parts of the service have in common.
#[derive(Debug)]
struct Shared {
    session: Connection,
    system: Connection,
    timing: Timing,
    /// Follows BlueZ. Only the watcher changes it.
    model: watch::Sender<Model>,
    /// What clients see. Only `service::publish` changes it.
    state: watch::Sender<State>,
    prompts: Prompts,
    pairings: Pairings,
    discovery: Discovery,
    /// BlueZ released the agent.
    released: Notify,
}

fn no_adapter() -> Error {
    Error::NotAvailable("there is no Bluetooth adapter".into())
}

/// Puts the service on the bus and starts watching the system.
pub async fn start(context: &Context) -> Result<()> {
    start_with(context, Timing::default()).await
}

/// Like [`start`], with other time limits.
pub async fn start_with(context: &Context, timing: Timing) -> Result<()> {
    let (prompts, events) = Prompts::new(timing.answer);
    let shared = Arc::new(Shared {
        session: context.session.clone(),
        system: context.system.clone(),
        timing,
        model: watch::Sender::default(),
        state: watch::Sender::default(),
        prompts,
        pairings: Pairings::default(),
        discovery: Discovery::default(),
        released: Notify::new(),
    });
    context
        .system
        .object_server()
        .at(agent::PATH, agent::Agent::new(shared.clone()))
        .await
        .map_err(Error::from_service)?;
    context
        .session
        .object_server()
        .at(service::PATH, service::Bluetooth::new(shared.clone()))
        .await
        .map_err(Error::from_service)?;
    let emitter = SignalEmitter::new(&context.session, service::PATH)
        .map_err(Error::from_service)?
        .into_owned();
    tokio::spawn(service::announce(events, emitter.clone()));
    tokio::spawn(service::publish(shared.clone(), emitter));
    tokio::spawn(watcher::Watcher::new(shared).await?.run());
    Ok(())
}
