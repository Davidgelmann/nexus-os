//! Hardware inventory and extra drivers.

mod devices;
mod drivers;
mod names;
mod packagekit;
mod service;
mod summary;

use nexus_core::{Context, Result};

pub use service::Sources;

/// Puts the service on the bus and starts watching the system.
pub async fn start(context: &Context) -> Result<()> {
    start_with(context, Sources::default()).await
}

/// Like [`start`], with other places to read from.
pub async fn start_with(context: &Context, sources: Sources) -> Result<()> {
    service::start(context, sources).await
}
