//! A stand-in for PackageKit.

use std::sync::{Arc, Mutex};

use zbus::message::Header;
use zbus::object_server::SignalEmitter;
use zbus::{Connection, ObjectServer, OwnedObjectPath};

use super::wait_for_name;

/// How the pretended installation ends.
#[derive(Clone, Copy, Debug)]
pub enum Install {
    Succeeds,
    /// Reports success and does nothing, as the apt backend does after some
    /// errors.
    DoesNothing,
    Refused,
    /// Waits for authorization without end.
    Hangs,
    /// Downloads until someone cancels.
    Downloads,
}

/// What clients asked for.
#[derive(Clone, Debug, Default)]
pub struct Log {
    pub resolved: Vec<Vec<String>>,
    pub installed: Vec<(u64, Vec<String>)>,
    pub interactive_hint: bool,
    pub interactive_flag: bool,
    /// How often `Cancel` was called.
    pub cancelled: u32,
}

/// PackageKit, with the signals that version 1.3.4 with its apt backend sends.
#[derive(Clone, Debug)]
pub struct FakePackageKit {
    log: Arc<Mutex<Log>>,
    install: Install,
}

impl FakePackageKit {
    pub async fn start(connection: &Connection, install: Install) -> Self {
        let fake = Self {
            log: Arc::default(),
            install,
        };
        let daemon = Daemon {
            fake: fake.clone(),
            transactions: 0,
        };
        let server = connection.object_server();
        server
            .at("/org/freedesktop/PackageKit", daemon)
            .await
            .unwrap();
        let name = "org.freedesktop.PackageKit";
        connection.request_name(name).await.unwrap();
        wait_for_name(connection, name).await;
        fake
    }

    pub fn log(&self) -> Log {
        self.log.lock().unwrap().clone()
    }
}

struct Daemon {
    fake: FakePackageKit,
    transactions: u32,
}

#[zbus::interface(name = "org.freedesktop.PackageKit")]
impl Daemon {
    async fn create_transaction(
        &mut self,
        #[zbus(object_server)] server: &ObjectServer,
    ) -> OwnedObjectPath {
        self.transactions += 1;
        let path = format!("/{}_test", self.transactions);
        let transaction = Transaction {
            fake: self.fake.clone(),
            status: 0,
            percentage: 101,
        };
        server.at(path.as_str(), transaction).await.unwrap();
        path.try_into().unwrap()
    }
}

struct Transaction {
    fake: FakePackageKit,
    status: u32,
    percentage: u32,
}

impl Transaction {
    fn is_installed(&self, id: &str) -> bool {
        let log = self.fake.log.lock().unwrap();
        matches!(self.fake.install, Install::Succeeds)
            && log
                .installed
                .iter()
                .any(|(_, ids)| ids.iter().any(|installed| installed == id))
    }

    async fn report(&mut self, emitter: &SignalEmitter<'_>, status: u32, percentage: u32) {
        self.status = status;
        self.percentage = percentage;
        self.status_changed(emitter).await.unwrap();
        self.percentage_changed(emitter).await.unwrap();
    }
}

#[zbus::interface(name = "org.freedesktop.PackageKit.Transaction")]
impl Transaction {
    #[zbus(property)]
    fn status(&self) -> u32 {
        self.status
    }
    #[zbus(property)]
    fn percentage(&self) -> u32 {
        self.percentage
    }

    fn set_hints(&self, hints: Vec<String>) {
        self.fake.log.lock().unwrap().interactive_hint =
            hints.iter().any(|hint| hint == "interactive=true");
    }

    async fn resolve(
        &self,
        filter: u64,
        packages: Vec<String>,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) {
        for package in &packages {
            let (name, architecture) = match package.split_once(':') {
                Some((name, architecture)) => (name, architecture),
                None => (&**package, "amd64"),
            };
            // The real one finds nothing if the filter and the name disagree.
            let expected = if architecture == "amd64" {
                1 << 18
            } else {
                1 << 1
            };
            assert_eq!(filter, expected, "not the filter for {package}");
            let version = if package.starts_with("linux") {
                "7.0"
            } else {
                "580"
            };
            let id = format!("{name};{version};{architecture};ubuntu");
            let info = if self.is_installed(&id) { 1 } else { 2 };
            emitter.package(info, &id, "a summary").await.unwrap();
        }
        self.fake.log.lock().unwrap().resolved.push(packages);
        emitter.finished(1, 10).await.unwrap();
    }

    async fn install_packages(
        &mut self,
        flags: u64,
        package_ids: Vec<String>,
        #[zbus(header)] header: Header<'_>,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) {
        let interactive = header
            .primary()
            .flags()
            .contains(zbus::message::Flags::ALLOW_INTERACTIVE_AUTH);
        {
            let mut log = self.fake.log.lock().unwrap();
            log.interactive_flag = interactive;
            log.installed.push((flags, package_ids));
        }
        // Waiting for authorization.
        self.report(&emitter, 31, 101).await;
        match self.fake.install {
            Install::Succeeds => {
                self.report(&emitter, 8, 25).await;
                self.report(&emitter, 9, 75).await;
                self.report(&emitter, 18, 100).await;
                emitter.finished(1, 10).await.unwrap();
            }
            Install::DoesNothing => emitter.finished(1, 10).await.unwrap(),
            Install::Refused => {
                let text = "Failed to obtain authentication.";
                emitter.error_code(48, text).await.unwrap();
                emitter.finished(2, 0).await.unwrap();
            }
            Install::Hangs => {}
            Install::Downloads => self.report(&emitter, 8, 25).await,
        }
    }

    async fn cancel(&self, #[zbus(signal_emitter)] emitter: SignalEmitter<'_>) {
        self.fake.log.lock().unwrap().cancelled += 1;
        emitter
            .error_code(17, "The task was stopped")
            .await
            .unwrap();
        emitter.finished(3, 10).await.unwrap();
    }

    #[zbus(signal)]
    async fn package(
        emitter: &SignalEmitter<'_>,
        info: u32,
        id: &str,
        summary: &str,
    ) -> zbus::Result<()>;
    #[zbus(signal)]
    async fn error_code(emitter: &SignalEmitter<'_>, code: u32, details: &str) -> zbus::Result<()>;
    #[zbus(signal)]
    async fn finished(emitter: &SignalEmitter<'_>, exit: u32, runtime: u32) -> zbus::Result<()>;
}
