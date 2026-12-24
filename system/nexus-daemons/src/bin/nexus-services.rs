//! Offers the NEXUS services on the session bus. Runs as the person who is
//! logged in and has no extra rights.

use std::process::ExitCode;
use std::time::Duration;

use nexus_core::{Context, Error, Result, bus, logging};
use tokio::signal::unix::{SignalKind, signal};

/// A service that needs longer to start is left out, so that a hanging one does
/// not keep the others from the bus.
const START_LIMIT: Duration = Duration::from_secs(20);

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
                let service = stringify!($service);
                match tokio::time::timeout(START_LIMIT, $service::start(&context)).await {
                    Ok(Ok(())) => {}
                    Ok(Err(error)) => tracing::error!(%error, service, "cannot start"),
                    Err(_) => tracing::error!(service, "did not start in time"),
                }
            }),*)
        };
    }
    start!(
        nexus_audio,
        nexus_bluetooth,
        nexus_flatpak,
        nexus_gaming,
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
        // zbus does not connect again, so systemd has to start this anew.
        () = context.system.closed() => {
            return Err(Error::NotAvailable("the system bus closed the connection".into()));
        }
    }
    Ok(())
}
