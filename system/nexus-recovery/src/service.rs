//! The D-Bus object `io.github.davidgelmann.NexusRecovery1`.

use std::sync::Arc;

use nexus_core::bus::{RECOVERY_PATH, RECOVERY_SERVICE};
use nexus_core::{Dict, Error, Result, dict};
use tokio::sync::Mutex;
use zbus::message::Header;
use zbus::object_server::SignalEmitter;
use zbus::{Connection, interface};

use crate::engine::{Engine, State};
use crate::polkit::{self, Action};
use crate::snapshot::{Id, check_description};

/// The object. Clones share everything.
#[derive(Clone, Debug)]
pub struct Recovery {
    engine: Engine,
    connection: Connection,
    /// Never held during disk work, so that properties can always be read.
    state: Arc<Mutex<State>>,
    /// Held from the reading of the state until it is stored, so that an old one
    /// never replaces a new one.
    refreshing: Arc<Mutex<()>>,
}

impl Recovery {
    /// Puts the object on the bus and then takes the name.
    pub async fn start(connection: &Connection, engine: Engine) -> Result<Self> {
        let recovery = Self {
            engine,
            connection: connection.clone(),
            state: Arc::default(),
            refreshing: Arc::default(),
        };
        let state = recovery.blocking(|engine| Ok(engine.refresh())).await?;
        if !state.unsupported.is_empty() {
            tracing::info!(reason = state.unsupported, "snapshots do not work here");
        }
        *recovery.state.lock().await = state;
        connection
            .object_server()
            .at(RECOVERY_PATH, recovery.clone())
            .await?;
        connection.request_name(RECOVERY_SERVICE).await?;
        Ok(recovery)
    }

    /// Reads the state again and announces what changed.
    pub async fn refresh(&self) -> Result<()> {
        let refreshing = self.refreshing.lock().await;
        let new = self.blocking(|engine| Ok(engine.refresh())).await?;
        let old = std::mem::replace(&mut *self.state.lock().await, new.clone());
        drop(refreshing);

        let emitter = SignalEmitter::new(&self.connection, RECOVERY_PATH)?;
        if old.unsupported.is_empty() != new.unsupported.is_empty() {
            self.supported_changed(&emitter).await?;
        }
        if old.unsupported != new.unsupported {
            self.unsupported_reason_changed(&emitter).await?;
        }
        if old.snapshots != new.snapshots {
            self.snapshots_changed(&emitter).await?;
        }
        if old.pending != new.pending {
            self.pending_restore_changed(&emitter).await?;
        }
        if old.booted != new.booted {
            self.booted_snapshot_changed(&emitter).await?;
        }
        Ok(())
    }

    /// Runs disk work outside the threads that answer the bus.
    async fn blocking<T: Send + 'static>(
        &self,
        work: impl FnOnce(&Engine) -> Result<T> + Send + 'static,
    ) -> Result<T> {
        let engine = self.engine.clone();
        tokio::task::spawn_blocking(move || work(&engine))
            .await
            .map_err(|error| Error::Failed(format!("the operation stopped: {error}")))?
    }

    /// Checks the computer, then the caller, and only then does the work.
    async fn authorized<T: Send + 'static>(
        &self,
        header: &Header<'_>,
        action: Action,
        work: impl FnOnce(&Engine) -> Result<T> + Send + 'static,
    ) -> Result<T> {
        let caller = header
            .sender()
            .ok_or_else(|| Error::NotAuthorized("the message has no sender".into()))?;
        // Nobody should type a password for something that cannot work.
        self.blocking(Engine::check_supported).await?;
        polkit::check(&self.connection, caller.as_str(), action).await?;
        tracing::info!(%caller, action = action.id(), "allowed");
        let result = self.blocking(work).await;
        if let Err(error) = &result {
            tracing::warn!(%error, action = action.id(), "failed");
        }
        // The work is done, whether or not somebody hears of it.
        if let Err(error) = self.refresh().await {
            tracing::warn!(%error, "cannot announce the change");
        }
        result
    }
}

#[interface(name = "io.github.davidgelmann.NexusRecovery1")]
impl Recovery {
    #[zbus(property)]
    async fn supported(&self) -> bool {
        self.state.lock().await.unsupported.is_empty()
    }

    #[zbus(property)]
    async fn unsupported_reason(&self) -> String {
        self.state.lock().await.unsupported.clone()
    }

    #[zbus(property)]
    async fn snapshots(&self) -> Vec<Dict> {
        let state = self.state.lock().await;
        state
            .snapshots
            .iter()
            .map(|snapshot| {
                dict! {
                    "id" => snapshot.id.as_str(),
                    "created" => snapshot.created,
                    "kind" => snapshot.kind.as_str(),
                    "description" => snapshot.description.as_str(),
                }
            })
            .collect()
    }

    #[zbus(property)]
    async fn pending_restore(&self) -> String {
        let state = self.state.lock().await;
        state
            .pending
            .as_ref()
            .map_or_else(String::new, Id::to_string)
    }

    #[zbus(property)]
    async fn booted_snapshot(&self) -> String {
        let state = self.state.lock().await;
        state
            .booted
            .as_ref()
            .map_or_else(String::new, Id::to_string)
    }

    async fn create_snapshot(
        &self,
        description: String,
        #[zbus(header)] header: Header<'_>,
    ) -> Result<String> {
        check_description(&description)?;
        self.authorized(&header, Action::Create, move |engine| {
            engine.create(&description)
        })
        .await
        .map(|id| id.to_string())
    }

    async fn delete_snapshot(&self, id: &str, #[zbus(header)] header: Header<'_>) -> Result<()> {
        let id = Id::parse(id)?;
        self.authorized(&header, Action::Delete, move |engine| engine.delete(&id))
            .await
    }

    async fn restore_snapshot(&self, id: &str, #[zbus(header)] header: Header<'_>) -> Result<()> {
        let id = Id::parse(id)?;
        self.authorized(&header, Action::Restore, move |engine| engine.restore(&id))
            .await
    }

    async fn cancel_restore(&self, #[zbus(header)] header: Header<'_>) -> Result<()> {
        self.authorized(&header, Action::Restore, Engine::cancel_restore)
            .await
    }
}
