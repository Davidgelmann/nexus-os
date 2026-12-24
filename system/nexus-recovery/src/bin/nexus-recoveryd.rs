//! Snapshots and restore on the system bus. Runs as root.
//!
//! `nexus-recoveryd` offers the D-Bus service. `nexus-recoveryd update-snapshot`
//! makes the snapshot before an update and ends.

use std::process::ExitCode;

use nexus_core::{Error, Result, logging};
use nexus_recovery::engine::Engine;
use nexus_recovery::host::Host;
use nexus_recovery::service::Recovery;
use tokio::signal::unix::{SignalKind, signal};
use zbus::Connection;

#[tokio::main(worker_threads = 2)]
async fn main() -> ExitCode {
    logging::init();
    let arguments: Vec<_> = std::env::args_os().skip(1).collect();
    let engine = Engine::new(Host::system());
    let result = match arguments.as_slice() {
        [] => serve(engine).await,
        [command] if command == "update-snapshot" => update_snapshot(engine).await,
        _ => {
            eprintln!("Usage: nexus-recoveryd [update-snapshot]");
            return ExitCode::from(2);
        }
    };
    match result {
        Ok(()) => ExitCode::SUCCESS,
        Err(error) => {
            tracing::error!(%error, "failed");
            ExitCode::FAILURE
        }
    }
}

async fn serve(engine: Engine) -> Result<()> {
    let connection = Connection::system().await?;
    // Before the name is taken, because the unit reloads the service early.
    let mut reload = signal(SignalKind::hangup())?;
    let mut terminate = signal(SignalKind::terminate())?;
    let mut interrupt = signal(SignalKind::interrupt())?;
    let recovery = Recovery::start(&connection, engine).await?;
    tracing::info!("the recovery service is ready");
    loop {
        tokio::select! {
            // The update snapshot is made by another process, which says so.
            _ = reload.recv() => {
                if let Err(error) = recovery.refresh().await {
                    tracing::warn!(%error, "cannot announce the change");
                }
            }
            _ = terminate.recv() => return Ok(()),
            _ = interrupt.recv() => return Ok(()),
        }
    }
}

async fn update_snapshot(engine: Engine) -> Result<()> {
    tokio::task::spawn_blocking(move || {
        // Not a failure: computers without the right layout have no snapshots.
        if let Err(Error::NotAvailable(reason)) = engine.check_supported() {
            tracing::info!(reason, "no snapshot before this update");
            return Ok(());
        }
        if engine.create_for_update()?.is_none() {
            tracing::info!("this update already has a snapshot");
        }
        Ok(())
    })
    .await
    .map_err(|error| Error::Failed(error.to_string()))?
}
