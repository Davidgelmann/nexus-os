//! Offers the NEXUS services on the session bus. Runs as the person who is
//! logged in and has no extra rights.

use std::process::ExitCode;

use nexus_core::{Context, Result, bus, logging};
use tokio::signal::unix::{SignalKind, signal};

#[tokio::main(worker_threads = 2)]
async fn main() -> ExitCode {
    logging::init();
    match run().await {
        Ok(()) => ExitCode::SUCCESS,
        Err(error) => {
            tracing::error!(%error, "cannot run the services");
            ExitCode::FAILURE
        }
    }
}

async fn run() -> Result<()> {
    let context = Context::connect().await?;
    // One broken service must not take the others down.
    macro_rules! start {
        ($($service:ident),* $(,)?) => {
            tokio::join!($(async {
                if let Err(error) = $service::start(&context).await {
                    tracing::error!(%error, service = stringify!($service), "cannot start");
                }
            }),*)
        };
    }
    start!(
        nexus_audio,
        nexus_bluetooth,
        nexus_flatpak,
        nexus_hardware,
        nexus_network,
        nexus_power,
        nexus_update,
    );
    // The name comes last, so that a client never finds half of the objects.
    context.session.request_name(bus::SERVICE).await?;
    tracing::info!("services are ready");

    let mut terminate = signal(SignalKind::terminate())?;
    let mut interrupt = signal(SignalKind::interrupt())?;
    tokio::select! {
        _ = terminate.recv() => {}
        _ = interrupt.recv() => {}
    }
    Ok(())
}
