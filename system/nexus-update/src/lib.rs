//! System package updates through PackageKit.

mod apt;
mod packagekit;
mod reboot;
mod service;
mod transaction;
mod wish;

use std::path::PathBuf;
use std::time::Duration;

use nexus_core::{Context, Result};

pub const PATH: &str = "/io/github/davidgelmann/Nexus1/Updates";

/// Places in the system and times that tests replace.
#[derive(Clone, Debug)]
pub struct Options {
    /// Ubuntu's packages create this file when they need a restart.
    pub reboot_required: PathBuf,
    /// The program that tells which archive offers a version.
    pub apt_cache: PathBuf,
    /// The program that tells which archives are not downloaded yet.
    pub apt_get: PathBuf,
    /// PackageKit's report about the last installation during a start.
    pub offline_results: PathBuf,
    /// Where this service remembers what the user wants. `None` without a home.
    pub state_folder: Option<PathBuf>,
    /// The first pause before PackageKit is asked again after a failure.
    pub retry_delay: Duration,
    /// The first pause between two attempts to restore an offline update.
    pub restore_delay: Duration,
}

impl Default for Options {
    fn default() -> Self {
        Self {
            reboot_required: "/run/reboot-required".into(),
            apt_cache: "/usr/bin/apt-cache".into(),
            apt_get: "/usr/bin/apt-get".into(),
            // The name has this spelling in PackageKit.
            offline_results: "/var/lib/PackageKit/offline-update-competed".into(),
            state_folder: wish::state_folder(),
            retry_delay: Duration::from_secs(10),
            restore_delay: Duration::from_secs(60),
        }
    }
}

/// Puts the service on the bus and starts watching the system.
pub async fn start(context: &Context) -> Result<()> {
    start_with(context, Options::default()).await
}

/// Like [`start`], with other [`Options`].
pub async fn start_with(context: &Context, options: Options) -> Result<()> {
    service::start(context, options).await
}
