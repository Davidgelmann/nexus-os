//! The D-Bus object.

use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex, MutexGuard, PoisonError};
use std::time::Duration;

use futures_util::StreamExt;
use nexus_core::jobs::{Event, Job, Jobs, finished_arguments};
use nexus_core::packagekit::{self, is_package_name};
use nexus_core::{Context, Dict, Error, Result, bus, process};
use tokio::sync::mpsc::UnboundedReceiver;
use zbus::Connection;
use zbus::object_server::SignalEmitter;

use crate::devices::{self, Device};
use crate::drivers::{self, Driver};
use crate::summary::{HostnameProxy, Summary};

/// Changes that come this close together cause one update.
const COALESCE: Duration = Duration::from_millis(200);

/// Where the inventory comes from. Tests put their own files here.
#[derive(Clone, Debug)]
pub struct Sources {
    /// The root of sysfs.
    pub sys: PathBuf,
    /// The root of procfs.
    pub proc: PathBuf,
    /// The database with the names of PCI devices.
    pub pci_ids: PathBuf,
    pub ubuntu_drivers: PathBuf,
    pub detect_virt: PathBuf,
}

impl Default for Sources {
    fn default() -> Self {
        Self {
            sys: "/sys".into(),
            proc: "/proc".into(),
            pci_ids: "/usr/share/misc/pci.ids".into(),
            ubuntu_drivers: "ubuntu-drivers".into(),
            detect_virt: "systemd-detect-virt".into(),
        }
    }
}

#[derive(Debug, Default)]
struct Inventory {
    summary: Summary,
    devices: Vec<Device>,
}

/// The packages of the last `ListDrivers`, and whether they are built in.
/// `None` before the tool has run.
type Offered = Option<BTreeMap<String, bool>>;

#[derive(Debug)]
struct Shared {
    system: Connection,
    sources: Sources,
    inventory: Mutex<Inventory>,
    /// Held while reading, so that an old result cannot replace a newer one.
    reading: tokio::sync::Mutex<()>,
    /// Held while the slow tool runs, so that it runs only once at a time.
    offered: tokio::sync::Mutex<Offered>,
    jobs: Jobs,
}

/// `io.github.davidgelmann.Nexus1.Hardware`
#[derive(Clone, Debug)]
pub struct Hardware {
    shared: Arc<Shared>,
}

/// Puts the object on the bus and starts watching.
pub async fn start(context: &Context, sources: Sources) -> Result<()> {
    let (jobs, events) = Jobs::new();
    // The files are read at once. The services can take longer and follow.
    let inventory = read_files(sources.clone()).await?;
    let hardware = Hardware {
        shared: Arc::new(Shared {
            system: context.system.clone(),
            sources,
            inventory: Mutex::new(inventory),
            reading: tokio::sync::Mutex::default(),
            offered: tokio::sync::Mutex::default(),
            jobs,
        }),
    };
    let path = format!("{}/Hardware", bus::ROOT_PATH);
    context
        .session
        .object_server()
        .at(path.as_str(), hardware.clone())
        .await?;
    let emitter = SignalEmitter::new(&context.session, path)?.into_owned();
    tokio::spawn(forward(events, emitter.clone()));
    tokio::spawn(hardware.watch(emitter));
    Ok(())
}

fn find_offer(offered: &Offered, package: &str) -> Result<bool> {
    offered
        .as_ref()
        .and_then(|offered| offered.get(package).copied())
        .ok_or_else(|| Error::InvalidArgument(format!("{package} is no driver for this computer")))
}

async fn read_files(sources: Sources) -> Result<Inventory> {
    tokio::task::spawn_blocking(move || Inventory {
        summary: Summary::read(&sources.sys, &sources.proc),
        devices: devices::read(&sources.sys, &sources.pci_ids),
    })
    .await
    .map_err(|error| Error::Failed(format!("cannot read the hardware: {error}")))
}

/// The name of the virtual machine or container, empty on real hardware.
async fn virtualization(tool: &Path) -> String {
    let arguments: [&str; 0] = [];
    // It prints "none" and fails on real hardware.
    match process::output(tool, &arguments, drivers::TIMEOUT).await {
        Ok(output) => match String::from_utf8_lossy(&output.stdout).trim() {
            "none" => String::new(),
            name => name.to_owned(),
        },
        Err(error) => {
            tracing::warn!(%error, "cannot detect virtual machines");
            String::new()
        }
    }
}

/// Turns the events of the jobs into signals.
async fn forward(mut events: UnboundedReceiver<Event>, emitter: SignalEmitter<'static>) {
    while let Some(event) = events.recv().await {
        let sent = match event {
            // This interface has no `Jobs` property.
            Event::ListChanged => Ok(()),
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

impl Hardware {
    fn inventory(&self) -> MutexGuard<'_, Inventory> {
        self.shared
            .inventory
            .lock()
            .unwrap_or_else(PoisonError::into_inner)
    }

    /// Reads everything again and announces what changed.
    async fn update(&self, emitter: &SignalEmitter<'_>) -> Result<()> {
        let _reading = self.shared.reading.lock().await;
        let mut new = read_files(self.shared.sources.clone()).await?;
        new.summary.virtualization = virtualization(&self.shared.sources.detect_virt).await;
        new.summary.add_hostnamed(&self.shared.system).await;
        let (summary, devices) = {
            let mut old = self.inventory();
            let changed = (old.summary != new.summary, old.devices != new.devices);
            *old = new;
            changed
        };
        if summary {
            self.summary_changed(emitter).await?;
        }
        if devices {
            self.devices_changed(emitter).await?;
        }
        Ok(())
    }

    /// Follows systemd-hostnamed, which announces a new hostname. The hardware
    /// itself is only read again on request, see the README.
    async fn watch(self, emitter: SignalEmitter<'static>) {
        // Subscribed before the first reading, so that no change is missed.
        let changes = self.hostname_changes().await;
        self.log_update(&emitter).await;
        let mut changes = match changes {
            Ok(changes) => changes,
            Err(error) => {
                tracing::warn!(%error, "cannot watch systemd-hostnamed");
                return;
            }
        };
        while changes.next().await.is_some() {
            // Takes in everything that follows closely.
            while let Ok(Some(())) = tokio::time::timeout(COALESCE, changes.next()).await {}
            self.log_update(&emitter).await;
        }
    }

    async fn log_update(&self, emitter: &SignalEmitter<'_>) {
        if let Err(error) = self.update(emitter).await {
            tracing::warn!(%error, "cannot update the inventory");
        }
    }

    /// One item for each change of a property and each start of the service.
    /// Its end is left out: it always stops when idle, and asking for the
    /// values would start it again.
    async fn hostname_changes(&self) -> zbus::Result<impl futures_util::Stream<Item = ()> + Unpin> {
        let proxy = HostnameProxy::builder(&self.shared.system)
            .cache_properties(zbus::proxy::CacheProperties::No)
            .build()
            .await?;
        let name = proxy.inner().destination().to_string();
        let properties = zbus::fdo::PropertiesProxy::builder(&self.shared.system)
            .destination(name.clone())
            .path(proxy.inner().path().to_owned())
            .build()
            .await?
            .receive_properties_changed()
            .await?;
        let owners = zbus::fdo::DBusProxy::new(&self.shared.system)
            .await?
            .receive_name_owner_changed_with_args(&[(0, name.as_str())])
            .await?
            .filter(|change| {
                let started = change.args().is_ok_and(|args| args.new_owner().is_some());
                std::future::ready(started)
            });
        Ok(futures_util::stream::select(
            properties.map(|_| ()),
            owners.map(|_| ()),
        ))
    }

    async fn list(&self) -> Result<Vec<Driver>> {
        let mut offered = self.shared.offered.lock().await;
        self.list_into(&mut offered).await
    }

    async fn list_into(&self, offered: &mut Offered) -> Result<Vec<Driver>> {
        let drivers = drivers::list(&self.shared.sources.ubuntu_drivers).await?;
        let packages = drivers
            .iter()
            .map(|driver| (driver.package.clone(), driver.builtin));
        *offered = Some(packages.collect());
        Ok(drivers)
    }

    /// Whether the package is built in, or an error if `ListDrivers` does not
    /// offer it. Runs the slow tool if it has not run yet.
    async fn offers(&self, package: &str) -> Result<bool> {
        let mut offered = self.shared.offered.lock().await;
        if offered.is_none() {
            self.list_into(&mut offered).await?;
        }
        find_offer(&offered, package)
    }

    async fn install(&self, package: String, job: &mut Job) -> Result<()> {
        job.progress(-1.0, "preparing");
        let builtin = self.offers(&package).await?;
        let sources = &self.shared.sources;
        let modules = if builtin {
            None
        } else {
            drivers::kernel_modules(&sources.ubuntu_drivers, &sources.sys, &package).await?
        };
        let packages: Vec<_> = modules.into_iter().chain([package]).collect();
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

#[zbus::interface(name = "io.github.davidgelmann.Nexus1.Hardware")]
impl Hardware {
    #[zbus(property)]
    fn summary(&self) -> Dict {
        self.inventory().summary.to_dict()
    }

    #[zbus(property)]
    fn devices(&self) -> Vec<Dict> {
        self.inventory()
            .devices
            .iter()
            .map(Device::to_dict)
            .collect()
    }

    async fn refresh(&self, #[zbus(signal_emitter)] emitter: SignalEmitter<'_>) -> Result<()> {
        self.update(&emitter).await
    }

    #[zbus(out_args("drivers"))]
    async fn list_drivers(&self) -> Result<Vec<Dict>> {
        Ok(self.list().await?.iter().map(Driver::to_dict).collect())
    }

    #[zbus(out_args("job"))]
    async fn install_driver(
        &self,
        package: String,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) -> Result<String> {
        if !is_package_name(&package) {
            return Err(Error::InvalidArgument("this is no package name".into()));
        }
        // The answer has to come at once. If the tool has not run yet or runs
        // now, the job checks the package.
        if let Ok(offered) = self.shared.offered.try_lock()
            && offered.is_some()
        {
            find_offer(&offered, &package)?;
        }
        // The contract has no way to cancel.
        let mut job = self.shared.jobs.start_exclusive("install", false)?;
        let id = job.id().to_owned();
        let hardware = self.clone();
        let emitter = emitter.into_owned();
        tokio::spawn(async move {
            let result = hardware.install(package, &mut job).await;
            job.finish(result);
            // The new driver may be in use already.
            hardware.log_update(&emitter).await;
        });
        Ok(id)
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
