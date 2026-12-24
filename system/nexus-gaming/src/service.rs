//! The D-Bus object.

use std::sync::{Arc, Mutex, MutexGuard, PoisonError};

use nexus_core::jobs::{Event, Job, Jobs, finished_arguments};
use nexus_core::{Context, Dict, Result, bus, packagekit};
use tokio::sync::mpsc::UnboundedReceiver;
use zbus::Connection;
use zbus::object_server::SignalEmitter;

use crate::checks::{self, Check};
use crate::facts::{Facts, Gpu, Software, Sources, Steam};

/// The values of the properties.
#[derive(Debug, Default, PartialEq)]
struct State {
    available: bool,
    steam: Steam,
    graphics: Vec<Gpu>,
    checks: Vec<Check>,
}

#[derive(Debug)]
struct Shared {
    system: Connection,
    sources: Sources,
    state: Mutex<State>,
    /// Held while checking, so that an old result cannot replace a newer one.
    checking: tokio::sync::Mutex<()>,
    jobs: Jobs,
}

/// `io.github.davidgelmann.Nexus1.Gaming`
#[derive(Clone, Debug)]
pub struct Gaming {
    shared: Arc<Shared>,
}

/// Puts the object on the bus. The first check follows in the background.
pub async fn start(context: &Context, sources: Sources) -> Result<()> {
    let (jobs, events) = Jobs::new();
    let gaming = Gaming {
        shared: Arc::new(Shared {
            system: context.system.clone(),
            sources,
            state: Mutex::default(),
            checking: tokio::sync::Mutex::default(),
            jobs,
        }),
    };
    let path = format!("{}/Gaming", bus::ROOT_PATH);
    context
        .session
        .object_server()
        .at(path.as_str(), gaming.clone())
        .await?;
    let emitter = SignalEmitter::new(&context.session, path)?.into_owned();
    tokio::spawn(gaming.clone().forward(events, emitter.clone()));
    tokio::spawn(async move { gaming.log_check(&emitter).await });
    Ok(())
}

impl Gaming {
    fn state(&self) -> MutexGuard<'_, State> {
        self.shared
            .state
            .lock()
            .unwrap_or_else(PoisonError::into_inner)
    }

    /// Turns the events of the jobs into signals.
    async fn forward(self, mut events: UnboundedReceiver<Event>, emitter: SignalEmitter<'static>) {
        while let Some(event) = events.recv().await {
            let sent = match event {
                Event::ListChanged => self.jobs_changed(&emitter).await,
                Event::Progress {
                    job,
                    fraction,
                    stage,
                } => emitter.job_progress(&job, fraction, &stage).await,
                Event::Finished { job, result } => {
                    let (success, error, message) = finished_arguments(&result);
                    emitter.job_finished(&job, success, &error, &message).await
                }
            };
            if let Err(error) = sent {
                tracing::warn!(%error, "cannot send a job signal");
            }
        }
    }

    /// Runs all checks and announces what changed.
    async fn check(&self, emitter: &SignalEmitter<'_>) -> Result<()> {
        let _checking = self.shared.checking.lock().await;
        let (new, result) = match Facts::read(&self.shared.sources).await {
            Ok(facts) => {
                let state = State {
                    available: true,
                    steam: facts.software.steam,
                    checks: checks::all(&facts),
                    graphics: facts.gpus,
                };
                (state, Ok(()))
            }
            Err(error) => (State::default(), Err(error)),
        };
        let (available, steam, graphics, checks) = {
            let mut old = self.state();
            let changed = (
                old.available != new.available,
                old.steam != new.steam,
                old.graphics != new.graphics,
                old.checks != new.checks,
            );
            *old = new;
            changed
        };
        if steam {
            self.steam_changed(emitter).await?;
        }
        if graphics {
            self.graphics_changed(emitter).await?;
        }
        if checks {
            self.checks_changed(emitter).await?;
        }
        // Last, so that the other values are there when a client learns this.
        if available {
            self.available_changed(emitter).await?;
        }
        result
    }

    async fn log_check(&self, emitter: &SignalEmitter<'_>) {
        if let Err(error) = self.check(emitter).await {
            tracing::warn!(%error, "cannot check whether games can run");
        }
    }

    /// Asks dpkg anew: another program can have changed packages.
    async fn missing(&self) -> Result<Vec<String>> {
        let software = Software::read(&self.shared.sources).await?;
        Ok(checks::missing(&software))
    }

    async fn run_install(&self, job: &mut Job) -> Result<()> {
        job.progress(-1.0, "preparing");
        let packages = self.missing().await?;
        if packages.is_empty() {
            return Ok(());
        }
        let cancel = job.cancel_token();
        packagekit::install(
            &self.shared.system,
            &packages,
            &cancel,
            |fraction, stage| {
                job.progress(fraction, stage);
            },
        )
        .await
    }
}

#[zbus::interface(name = "io.github.davidgelmann.Nexus1.Gaming")]
impl Gaming {
    #[zbus(property)]
    fn available(&self) -> bool {
        self.state().available
    }

    #[zbus(property)]
    fn steam(&self) -> Dict {
        self.state().steam.to_dict()
    }

    #[zbus(property)]
    fn graphics(&self) -> Vec<Dict> {
        self.state().graphics.iter().map(Gpu::to_dict).collect()
    }

    #[zbus(property)]
    fn checks(&self) -> Vec<Dict> {
        self.state().checks.iter().map(Check::to_dict).collect()
    }

    #[zbus(property)]
    fn jobs(&self) -> Vec<Dict> {
        self.shared.jobs.list()
    }

    async fn refresh(&self, #[zbus(signal_emitter)] emitter: SignalEmitter<'_>) -> Result<()> {
        self.check(&emitter).await
    }

    #[zbus(out_args("packages"))]
    async fn list_missing(&self) -> Result<Vec<String>> {
        self.missing().await
    }

    #[zbus(out_args("job"))]
    async fn install(&self, #[zbus(signal_emitter)] emitter: SignalEmitter<'_>) -> Result<String> {
        let mut job = self.shared.jobs.start_exclusive("install", true)?;
        let id = job.id().to_owned();
        let gaming = self.clone();
        let emitter = emitter.into_owned();
        tokio::spawn(async move {
            let result = gaming.run_install(&mut job).await;
            job.finish(result);
            // Also after a failure, which can leave some packages installed.
            gaming.log_check(&emitter).await;
        });
        Ok(id)
    }

    async fn cancel_job(&self, job: String) -> Result<()> {
        self.shared.jobs.cancel(&job)
    }

    #[zbus(signal)]
    async fn job_progress(
        emitter: &SignalEmitter<'_>,
        job: &str,
        fraction: f64,
        stage: &str,
    ) -> zbus::Result<()>;

    #[zbus(signal)]
    async fn job_finished(
        emitter: &SignalEmitter<'_>,
        job: &str,
        success: bool,
        error: &str,
        message: &str,
    ) -> zbus::Result<()>;
}
