//! Network connections through NetworkManager.

mod activation;
mod model;
mod nm;
#[cfg(test)]
#[path = "../tests/common/real.rs"]
mod real;
mod service;
mod watcher;
mod wifi;

pub use service::start;
