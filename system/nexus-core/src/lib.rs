//! Shared parts of the NEXUS services: errors, bus names, logging, dictionaries
//! and long-running jobs.

pub mod bus;
pub mod dict;
mod error;
pub mod jobs;
pub mod logging;
#[cfg(feature = "testing")]
pub mod testing;

pub use bus::Context;
pub use dict::Dict;
pub use error::{Error, Result};
