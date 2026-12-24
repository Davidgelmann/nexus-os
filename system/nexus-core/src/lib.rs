//! Shared parts of the NEXUS services: errors, bus names, logging, dictionaries,
//! long-running jobs, tools and the installation of packages.

pub mod bus;
pub mod dict;
mod error;
pub mod jobs;
pub mod logging;
pub mod packagekit;
pub mod process;
#[cfg(feature = "testing")]
pub mod testing;

pub use bus::Context;
pub use dict::Dict;
pub use error::{Error, Result};
