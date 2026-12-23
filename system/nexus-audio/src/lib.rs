//! Volume and sound devices through PipeWire's PulseAudio interface.

use nexus_core::{Context, Result};

/// Puts the service on the bus and starts watching the system.
pub async fn start(_context: &Context) -> Result<()> {
    Ok(())
}
