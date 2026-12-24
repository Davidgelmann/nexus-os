//! Flatpak applications and their sources.

mod appstream;
mod catalogue;
mod error;
mod installation;
mod monitor;
mod refs;
mod service;
mod thread;
mod transaction;
mod user_data;

use std::path::PathBuf;

use libflatpak::glib;
use nexus_core::{Context, Result};

pub use installation::Location;

/// What the service works on. Tests use folders of their own.
#[derive(Clone, Debug)]
pub struct Options {
    pub location: Location,
    /// The home folder, for the data of removed applications.
    pub home: PathBuf,
    /// The person's own Flatpak installation. It shares that data.
    pub personal_installation: PathBuf,
    /// Preferred languages, for example `de_DE`, `de`.
    pub languages: Vec<String>,
}

impl Options {
    /// The system-wide installation and the person who runs this process.
    pub fn from_environment() -> Self {
        Self {
            location: Location::System,
            home: glib::home_dir(),
            personal_installation: std::env::var_os("FLATPAK_USER_DIR")
                .map_or_else(|| glib::user_data_dir().join("flatpak"), PathBuf::from),
            languages: glib::language_names()
                .into_iter()
                .map(String::from)
                .collect(),
        }
    }
}

/// Puts the service on the bus and starts watching the system.
pub async fn start(context: &Context) -> Result<()> {
    start_with(context, Options::from_environment()).await
}

/// Like [`start`], for another installation.
pub async fn start_with(context: &Context, options: Options) -> Result<()> {
    service::start(context, options).await
}
