//! Batteries, power profiles, brightness and power actions.

mod backlight;
mod bus;
mod logind;
mod profiles;
mod state;
mod uevent;
mod upower;
mod watch;

use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex, PoisonError};
use std::time::Duration;

use nexus_core::bus::ROOT_PATH;
use nexus_core::{Context, Dict, Error, Result};
use tokio::sync::{Notify, mpsc};
use zbus::Connection;
use zbus::message::Header;
use zbus::object_server::SignalEmitter;

use backlight::Backlight;
use state::Shared;

/// How long `start` waits for the services below, so that the first client sees
/// real values. A service that needs longer is announced when it answers.
const START_LIMIT: Duration = Duration::from_millis(500);

/// Puts the service on the bus and starts watching the system.
pub async fn start(context: &Context) -> Result<()> {
    let changed = Arc::new(Notify::new());
    if let Err(error) = uevent::watch(changed.clone()) {
        tracing::warn!(%error, "cannot watch the brightness");
    }
    start_with(context, Path::new(backlight::ROOT), changed).await
}

/// Like [`start`], with another folder than `/sys/class/backlight`. The
/// brightness is read again after each notification of `changed`. For tests.
pub async fn start_with(context: &Context, backlights: &Path, changed: Arc<Notify>) -> Result<()> {
    let path = format!("{ROOT_PATH}/Power");
    let emitter = SignalEmitter::new(&context.session, path.clone()).map_err(bus::service_error)?;
    let shared = Arc::new(Shared::new(emitter));
    let found = Backlight::find(backlights);
    shared.update(|snapshot| snapshot.backlight = found).await;
    let power = Power {
        system: context.system.clone(),
        shared: shared.clone(),
        backlights: backlights.to_owned(),
        writing: tokio::sync::Mutex::new(()),
        newest: Mutex::default(),
    };
    context
        .session
        .object_server()
        .at(path, power)
        .await
        .map_err(bus::service_error)?;

    // Firmware can change the brightness without telling the kernel, mostly
    // when the power supply changes or after sleep. So look then, too.
    let (ready, mut waiting) = mpsc::channel(1);
    let system = &context.system;
    watch::follow::<upower::UPower>(system, &shared, ready.clone(), &changed);
    watch::follow::<profiles::PowerProfiles>(system, &shared, ready.clone(), &changed);
    watch::follow::<logind::Logind>(system, &shared, ready, &changed);
    tokio::spawn(follow_backlight(shared, backlights.to_owned(), changed));
    // Ends when every watcher has dropped its sender.
    let _ = tokio::time::timeout(START_LIMIT, waiting.recv()).await;
    Ok(())
}

async fn follow_backlight(shared: Arc<Shared>, root: PathBuf, changed: Arc<Notify>) {
    loop {
        changed.notified().await;
        watch::settle(&changed).await;
        let found = Backlight::find(&root);
        shared.update(|snapshot| snapshot.backlight = found).await;
    }
}

/// The object on the session bus.
#[derive(Debug)]
struct Power {
    system: Connection,
    shared: Arc<Shared>,
    backlights: PathBuf,
    /// Held while a brightness is written.
    writing: tokio::sync::Mutex<()>,
    /// Sender and serial number of the newest request for a brightness.
    newest: Mutex<Option<(String, u32)>>,
}

impl Power {
    /// Notes a request for a brightness and tells whether it is the newest of
    /// its sender. A slider sends many at once. Each runs in a task of its own,
    /// so without this an old one could win.
    fn is_newest(&self, request: &(String, u32)) -> bool {
        let mut newest = self.newest.lock().unwrap_or_else(PoisonError::into_inner);
        match &*newest {
            Some((sender, serial)) if *sender == request.0 && *serial > request.1 => false,
            _ => {
                *newest = Some(request.clone());
                true
            }
        }
    }

    async fn write_brightness(&self, fraction: f64) -> Result<()> {
        let backlight = Backlight::find(&self.backlights)
            .ok_or_else(|| Error::NotAvailable("there is no built-in display".into()))?;
        let level = backlight.level_for(fraction)?;
        logind::set_backlight(&self.system, &backlight.name, level).await?;
        let found = Backlight::find(&self.backlights);
        self.shared
            .update_except("Brightness", |snapshot| snapshot.backlight = found)
            .await;
        Ok(())
    }
}

#[zbus::interface(name = "io.github.davidgelmann.Nexus1.Power")]
impl Power {
    #[zbus(property)]
    async fn available(&self) -> bool {
        self.shared.read().await.batteries.available
    }

    #[zbus(property)]
    async fn has_battery(&self) -> bool {
        self.shared.read().await.batteries.present
    }

    #[zbus(property)]
    async fn on_battery(&self) -> bool {
        self.shared.read().await.batteries.on_battery
    }

    #[zbus(property)]
    async fn percentage(&self) -> f64 {
        self.shared.read().await.batteries.percentage
    }

    #[zbus(property)]
    async fn state(&self) -> String {
        self.shared.read().await.batteries.state.to_owned()
    }

    #[zbus(property)]
    async fn seconds_to_empty(&self) -> i64 {
        self.shared.read().await.batteries.seconds_to_empty
    }

    #[zbus(property)]
    async fn seconds_to_full(&self) -> i64 {
        self.shared.read().await.batteries.seconds_to_full
    }

    #[zbus(property)]
    async fn devices(&self) -> Vec<Dict> {
        self.shared.read().await.devices()
    }

    #[zbus(property)]
    async fn profile(&self) -> String {
        self.shared.read().await.profiles.active.clone()
    }

    #[zbus(property)]
    async fn set_profile(&self, profile: String) -> Result<()> {
        profiles::activate(&self.system, &self.shared, &profile).await
    }

    #[zbus(property)]
    async fn profiles(&self) -> Vec<String> {
        self.shared.read().await.profiles.supported.clone()
    }

    #[zbus(property)]
    async fn has_backlight(&self) -> bool {
        self.shared.read().await.backlight.is_some()
    }

    #[zbus(property)]
    async fn brightness(&self) -> f64 {
        self.shared.read().await.brightness()
    }

    #[zbus(property)]
    async fn set_brightness(
        &self,
        fraction: f64,
        #[zbus(header)] header: Option<Header<'_>>,
    ) -> Result<()> {
        let request = header.map(|header| {
            let sender = header.sender().map(ToString::to_string);
            let serial = header.primary().serial_num().get();
            (sender.unwrap_or_default(), serial)
        });
        let is_newest = || {
            request
                .as_ref()
                .is_none_or(|request| self.is_newest(request))
        };
        is_newest();
        let _writing = self.writing.lock().await;
        if !is_newest() {
            // The person already chose another value.
            return Ok(());
        }
        self.write_brightness(fraction).await
    }

    #[zbus(property)]
    async fn actions(&self) -> Vec<String> {
        let actions = self.shared.read().await.actions();
        actions.into_iter().map(str::to_owned).collect()
    }

    async fn perform(&self, action: &str) -> Result<()> {
        logind::perform(&self.system, &self.shared, action).await
    }
}
