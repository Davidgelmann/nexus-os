//! System package updates through PackageKit.

mod apt;
mod packagekit;
mod reboot;
mod service;
mod transaction;

use std::path::PathBuf;

use nexus_core::{Context, Result};

pub const PATH: &str = "/io/github/davidgelmann/Nexus1/Updates";

/// Places in the system that tests replace.
#[derive(Clone, Debug)]
pub struct Options {
    /// Ubuntu's packages create this file when they need a restart.
    pub reboot_required: PathBuf,
    /// The program that tells which archive offers a version.
    pub apt_cache: PathBuf,
}

impl Default for Options {
    fn default() -> Self {
        Self {
            reboot_required: "/run/reboot-required".into(),
            apt_cache: "/usr/bin/apt-cache".into(),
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
