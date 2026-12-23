//! System package updates through PackageKit.

use nexus_core::{Context, Result};

/// Puts the service on the bus and starts watching the system.
pub async fn start(_context: &Context) -> Result<()> {
    Ok(())
}
