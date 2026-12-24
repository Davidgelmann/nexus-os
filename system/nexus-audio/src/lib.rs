//! Volume and sound devices through PipeWire's PulseAudio interface.

mod mixer;
mod model;
mod pulse;
mod service;
mod volume;

use nexus_core::{Context, Result};

/// Puts the service on the bus and starts watching the sound server.
pub async fn start(context: &Context) -> Result<()> {
    start_with(context, None).await
}

/// Like [`start`], but for the sound server at `server`, for example
/// `unix:/run/user/1000/pulse/native`. `None` finds it the way every
/// PulseAudio client does.
pub async fn start_with(context: &Context, server: Option<String>) -> Result<()> {
    let mixer = mixer::Mixer::start(server);
    service::start(context, mixer).await
}
