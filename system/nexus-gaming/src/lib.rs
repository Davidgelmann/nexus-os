//! Whether this computer is ready for Steam and Proton, and what is missing.

mod checks;
mod facts;
mod packages;
mod service;
mod vulkan;

use nexus_core::{Context, Result};

pub use facts::Sources;

/// Puts the service on the bus and runs the first check in the background.
pub async fn start(context: &Context) -> Result<()> {
    start_with(context, Sources::default()).await
}

/// Like [`start`], with other places to read from.
pub async fn start_with(context: &Context, sources: Sources) -> Result<()> {
    service::start(context, sources).await
}
