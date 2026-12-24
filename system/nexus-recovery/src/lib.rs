//! Btrfs snapshots and restore of the system.
//!
//! [`engine`] does the work and knows nothing of D-Bus. [`service`] offers it
//! on the system bus and asks polkit before every change.

mod btrfs;
pub mod config;
mod dpkg;
pub mod engine;
mod grub;
pub mod host;
mod layout;
mod nested;
mod polkit;
pub mod service;
pub mod snapshot;
mod top;

/// Subvolume that is the root of the system.
pub const ROOT: &str = "@";
/// Subvolume in the top level that holds the snapshots.
pub const SNAPSHOTS: &str = "@nexus-snapshots";
