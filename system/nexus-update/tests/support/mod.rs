//! What the tests share: a client for the NEXUS interface and a PackageKit
//! that follows the rules of `packagekitd` 1.3.4 without touching packages.
#![allow(dead_code)] // Each test program uses a part of it.

pub mod packagekit;

use std::time::Duration;

use futures_util::StreamExt;
use nexus_core::Dict;
use zbus::Connection;
use zbus::proxy::CacheProperties;

pub const PATH: &str = nexus_update::PATH;
pub const XML: &str = include_str!("../../../interfaces/io.github.davidgelmann.Nexus1.Updates.xml");

#[zbus::proxy(
    interface = "io.github.davidgelmann.Nexus1.Updates",
    default_service = "io.github.davidgelmann.Nexus1",
    default_path = "/io/github/davidgelmann/Nexus1/Updates"
)]
pub trait Updates {
    fn check(&self) -> zbus::Result<String>;
    fn install(&self) -> zbus::Result<String>;
    fn prepare_offline(&self) -> zbus::Result<String>;
    fn cancel_offline(&self) -> zbus::Result<()>;
    fn cancel_job(&self, job: &str) -> zbus::Result<()>;
    #[zbus(property)]
    fn available(&self) -> zbus::Result<bool>;
    #[zbus(property)]
    fn updates(&self) -> zbus::Result<Vec<Dict>>;
    #[zbus(property)]
    fn last_checked(&self) -> zbus::Result<i64>;
    #[zbus(property)]
    fn reboot_required(&self) -> zbus::Result<bool>;
    #[zbus(property)]
    fn offline_prepared(&self) -> zbus::Result<bool>;
    #[zbus(property)]
    fn jobs(&self) -> zbus::Result<Vec<Dict>>;
    #[zbus(signal)]
    fn job_progress(&self, job: String, fraction: f64, stage: String) -> zbus::Result<()>;
    #[zbus(signal)]
    fn job_finished(
        &self,
        job: String,
        success: bool,
        error: String,
        message: String,
    ) -> zbus::Result<()>;
}

/// A client that sees every result, also one that is sent before the reply.
pub struct Client {
    pub proxy: UpdatesProxy<'static>,
    finished: JobFinishedStream,
}

/// Success, short error name and message of a finished job.
pub type Finished = (bool, String, String);

impl Client {
    pub async fn new(connection: &Connection) -> Self {
        let proxy = UpdatesProxy::builder(connection)
            .cache_properties(CacheProperties::No)
            .build()
            .await
            .unwrap();
        let finished = proxy.receive_job_finished().await.unwrap();
        Self { proxy, finished }
    }

    /// The result of `job`, or of the next job without one.
    pub async fn result(&mut self, job: Option<&str>) -> Finished {
        let search = async {
            loop {
                let signal = self.finished.next().await.unwrap();
                let args = signal.args().unwrap();
                if job.is_none_or(|job| args.job == job) {
                    let error = args.error.rsplit('.').next().unwrap_or_default();
                    return (args.success, error.to_owned(), args.message.clone());
                }
            }
        };
        tokio::time::timeout(Duration::from_secs(120), search)
            .await
            .expect("no JobFinished")
    }

    /// Name and kind of each update.
    pub async fn kinds(&self) -> Vec<(String, String)> {
        let updates = self.proxy.updates().await.unwrap();
        updates
            .iter()
            .map(|update| (text(update, "name"), text(update, "kind")))
            .collect()
    }

    pub async fn cancellable(&self) -> Option<bool> {
        let jobs = self.proxy.jobs().await.unwrap();
        jobs.first()
            .map(|job| bool::try_from(&*job["cancellable"]).unwrap())
    }
}

pub fn text(dict: &Dict, key: &str) -> String {
    <&str>::try_from(&*dict[key]).unwrap().to_owned()
}

/// The short name of a D-Bus error that a method returned.
pub fn error_name<T: std::fmt::Debug>(result: zbus::Result<T>) -> String {
    match result {
        Err(zbus::Error::MethodError(name, ..)) => {
            name.rsplit('.').next().unwrap_or_default().to_owned()
        }
        other => panic!("expected an error of the contract, got {other:?}"),
    }
}
