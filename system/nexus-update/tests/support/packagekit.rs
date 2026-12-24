//! PackageKit without packages. The rules come from `src/pk-engine.c`,
//! `src/pk-transaction.c` and `lib/packagekit-glib2/pk-offline-private.c`.

use std::collections::HashMap;
use std::sync::atomic::{AtomicU32, Ordering};
use std::sync::{Arc, Mutex, MutexGuard};

use tokio::sync::Notify;
use zbus::message::Header;
use zbus::object_server::SignalEmitter;
use zbus::{Connection, OwnedObjectPath, Variant, fdo, interface};

const PATH: &str = "/org/freedesktop/PackageKit";
const ONLY_TRUSTED: u64 = 1 << 1;
const ONLY_DOWNLOAD: u64 = 1 << 3;

pub const BUGFIX: u32 = 6;
pub const SECURITY: u32 = 8;
pub const BLOCKED: u32 = 9;
pub const NEW_DEPENDENCY: u32 = 27;

/// The system that the mock pretends to manage.
#[derive(Debug)]
pub struct World {
    /// Info, package ID and summary, as `GetUpdates` lists them.
    pub updates: Vec<(u32, String, String)>,
    /// What the next refresh finds in addition.
    pub after_refresh: Vec<(u32, String, String)>,
    pub seconds_since_refresh: u32,
    pub prepared: Option<Vec<String>>,
    pub triggered: bool,
    /// The packages come from an unsigned source.
    pub unsigned: bool,
    /// polkit says no.
    pub deny: bool,
    /// The installation ends with `RequireRestart`.
    pub needs_restart: bool,
    /// Installations report success and change nothing.
    pub does_nothing: bool,
    /// `GetUpdates` fails.
    pub lists_fail: bool,
    /// Downloads fail because there is no network.
    pub offline: bool,
    /// The next `Cancel` is refused, as when dpkg has just started.
    pub refuse_cancel: bool,
    /// polkit refuses `CancelOffline` only.
    pub deny_cancel_offline: bool,
    /// Transactions stop in this phase until `release` or a cancellation.
    pub hold: Option<Phase>,
    /// Every accepted request, for example `UpdatePackages 2 [..]`.
    pub calls: Vec<String>,
    pub hints: Vec<Vec<String>>,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Phase {
    /// polkit shows its dialog.
    Authorization,
    Refresh,
    Download,
    Install,
    /// polkit shows its dialog for the end of an offline update.
    CancelOffline,
}

pub struct PackageKit {
    pub connection: Connection,
    world: Arc<Mutex<World>>,
    release: Arc<Notify>,
}

pub fn package(info: u32, name: &str) -> (u32, String, String) {
    (
        info,
        format!("{name};2.0;amd64;ubuntu-resolute-updates-main"),
        format!("The {name} package"),
    )
}

impl PackageKit {
    pub async fn start(connection: Connection, updates: Vec<(u32, String, String)>) -> Self {
        let world = Arc::new(Mutex::new(World {
            updates,
            after_refresh: vec![],
            seconds_since_refresh: u32::MAX,
            prepared: None,
            triggered: false,
            unsigned: false,
            deny: false,
            needs_restart: false,
            does_nothing: false,
            lists_fail: false,
            offline: false,
            refuse_cancel: false,
            deny_cancel_offline: false,
            hold: None,
            calls: vec![],
            hints: vec![],
        }));
        let release = Arc::new(Notify::new());
        let server = connection.object_server();
        let daemon = Daemon {
            world: world.clone(),
            release: release.clone(),
            next: AtomicU32::new(1),
        };
        server.at(PATH, daemon).await.unwrap();
        let offline = Offline {
            world: world.clone(),
            release: release.clone(),
        };
        server.at(PATH, offline).await.unwrap();
        connection
            .request_name("org.freedesktop.PackageKit")
            .await
            .unwrap();
        Self {
            connection,
            world,
            release,
        }
    }

    pub fn world(&self) -> MutexGuard<'_, World> {
        self.world.lock().unwrap()
    }

    pub fn release(&self) {
        self.world().hold = None;
        self.release.notify_one();
    }

    /// How often `prefix` was called.
    pub fn count(&self, prefix: &str) -> usize {
        let world = self.world();
        let calls = world.calls.iter();
        calls.filter(|call| call.starts_with(prefix)).count()
    }

    pub async fn updates_changed(&self) {
        updates_changed(&self.connection).await;
    }

    /// What happens after `apt update` or an installation by another program:
    /// apt's hook calls `StateHasChanged`, which drops the prepared updates.
    pub async fn changed_by_apt(&self) {
        invalidate(&self.world, &self.connection).await;
        self.updates_changed().await;
    }

    pub async fn stop(self) {
        self.connection.close().await.unwrap();
    }
}

async fn updates_changed(connection: &Connection) {
    let emitter = SignalEmitter::new(connection, PATH).unwrap();
    Daemon::updates_changed(&emitter).await.unwrap();
}

/// Removes the files of an offline update. As in the real daemon, only the
/// file monitor of `UpdatePrepared` reports it, `UpdateTriggered` is silent.
async fn invalidate(world: &Mutex<World>, connection: &Connection) {
    {
        let mut world = world.lock().unwrap();
        world.triggered = false;
        if world.prepared.take().is_none() {
            return;
        }
    }
    offline_changed(connection, "UpdatePrepared", false).await;
}

async fn offline_changed(connection: &Connection, property: &str, value: bool) {
    let emitter = SignalEmitter::new(connection, PATH).unwrap();
    fdo::Properties::properties_changed(
        &emitter,
        "org.freedesktop.PackageKit.Offline".try_into().unwrap(),
        HashMap::from([(property, Variant::from(value))]),
        (&[]).into(),
    )
    .await
    .unwrap();
}

struct Daemon {
    world: Arc<Mutex<World>>,
    release: Arc<Notify>,
    next: AtomicU32,
}

#[interface(name = "org.freedesktop.PackageKit")]
impl Daemon {
    async fn create_transaction(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] connection: &Connection,
    ) -> OwnedObjectPath {
        let number = self.next.fetch_add(1, Ordering::Relaxed);
        let path = OwnedObjectPath::try_from(format!("/{number}_abcdefab")).unwrap();
        let transaction = Transaction {
            sender: header.sender().unwrap().to_string(),
            used: false,
            cancel: Arc::new(Notify::new()),
            world: self.world.clone(),
            release: self.release.clone(),
        };
        connection
            .object_server()
            .at(&path, transaction)
            .await
            .unwrap();
        path
    }

    async fn get_time_since_action(&self, role: u32) -> u32 {
        assert_eq!(role, 13, "the role of RefreshCache");
        self.world.lock().unwrap().seconds_since_refresh
    }

    #[zbus(property)]
    async fn backend_name(&self) -> String {
        "apt".into()
    }

    #[zbus(signal)]
    async fn updates_changed(emitter: &SignalEmitter<'_>) -> zbus::Result<()>;
}

/// The errors have the names that GLib makes from an unregistered domain.
#[derive(Debug, zbus::DBusError)]
#[zbus(prefix = "org.gtk.GDBus.UnmappedGError.Quark._pk_2dengine_2derror_2dquark")]
enum EngineError {
    #[zbus(error)]
    ZBus(zbus::Error),
    /// Denied
    Code0(String),
    /// Invalid state
    Code1(String),
}

struct Offline {
    world: Arc<Mutex<World>>,
    release: Arc<Notify>,
}

#[interface(name = "org.freedesktop.PackageKit.Offline")]
impl Offline {
    async fn trigger(
        &self,
        action: String,
        #[zbus(connection)] connection: &Connection,
    ) -> Result<(), EngineError> {
        assert_eq!(action, "reboot");
        {
            let mut world = self.world.lock().unwrap();
            world.calls.push("Trigger".into());
            if world.deny {
                return Err(EngineError::Code0("failed to obtain auth".into()));
            }
            if world.prepared.is_none() {
                return Err(EngineError::Code1("Prepared update not found".into()));
            }
            world.triggered = true;
        }
        offline_changed(connection, "UpdateTriggered", true).await;
        Ok(())
    }

    async fn cancel(&self, #[zbus(connection)] connection: &Connection) -> Result<(), EngineError> {
        let hold = {
            let mut world = self.world.lock().unwrap();
            world.calls.push("OfflineCancel".into());
            world.hold == Some(Phase::CancelOffline)
        };
        if hold {
            self.release.notified().await;
        }
        {
            let mut world = self.world.lock().unwrap();
            if world.deny || world.deny_cancel_offline {
                return Err(EngineError::Code0("failed to obtain auth".into()));
            }
            world.triggered = false;
        }
        offline_changed(connection, "UpdateTriggered", false).await;
        Ok(())
    }

    #[zbus(property)]
    async fn update_prepared(&self) -> bool {
        self.world.lock().unwrap().prepared.is_some()
    }

    #[zbus(property)]
    async fn update_triggered(&self) -> bool {
        self.world.lock().unwrap().triggered
    }
}

#[derive(Debug, zbus::DBusError)]
#[zbus(prefix = "org.freedesktop.PackageKit.Transaction")]
enum TransactionError {
    #[zbus(error)]
    ZBus(zbus::Error),
    RefusedByPolicy(String),
    InvalidState(String),
}

struct Transaction {
    sender: String,
    used: bool,
    cancel: Arc<Notify>,
    world: Arc<Mutex<World>>,
    release: Arc<Notify>,
}

#[interface(name = "org.freedesktop.PackageKit.Transaction")]
impl Transaction {
    async fn set_hints(
        &self,
        hints: Vec<String>,
        #[zbus(header)] header: Header<'_>,
    ) -> Result<(), TransactionError> {
        self.check_sender(&header)?;
        self.world.lock().unwrap().hints.push(hints);
        Ok(())
    }

    async fn refresh_cache(
        &mut self,
        _force: bool,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] connection: &Connection,
    ) -> Result<(), TransactionError> {
        self.begin(&header, "RefreshCache".into())?;
        self.spawn(connection, &header, Role::Refresh);
        Ok(())
    }

    async fn get_updates(
        &mut self,
        filter: u64,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] connection: &Connection,
    ) -> Result<(), TransactionError> {
        self.begin(&header, format!("GetUpdates {filter}"))?;
        self.spawn(connection, &header, Role::GetUpdates);
        Ok(())
    }

    async fn update_packages(
        &mut self,
        transaction_flags: u64,
        package_ids: Vec<String>,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] connection: &Connection,
    ) -> Result<(), TransactionError> {
        self.begin(
            &header,
            format!("UpdatePackages {transaction_flags} {package_ids:?}"),
        )?;
        self.spawn(
            connection,
            &header,
            Role::Update {
                flags: transaction_flags,
                ids: package_ids,
            },
        );
        Ok(())
    }

    async fn cancel(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) -> Result<(), TransactionError> {
        self.check_sender(&header)?;
        let refused = {
            let mut world = self.world.lock().unwrap();
            world.calls.push("Cancel".into());
            std::mem::take(&mut world.refuse_cancel)
        };
        if refused {
            for allowed in [false, true] {
                fdo::Properties::properties_changed(
                    &emitter,
                    "org.freedesktop.PackageKit.Transaction".try_into().unwrap(),
                    HashMap::from([("AllowCancel", Variant::from(allowed))]),
                    (&[]).into(),
                )
                .await?;
            }
            return Err(TransactionError::InvalidState("cannot cancel now".into()));
        }
        self.cancel.notify_one();
        Ok(())
    }

    #[zbus(signal)]
    async fn packages(
        emitter: &SignalEmitter<'_>,
        packages: Vec<(u32, String, String)>,
    ) -> zbus::Result<()>;
    #[zbus(signal)]
    async fn error_code(emitter: &SignalEmitter<'_>, code: u32, details: &str) -> zbus::Result<()>;
    #[zbus(signal)]
    async fn require_restart(
        emitter: &SignalEmitter<'_>,
        restart: u32,
        package_id: &str,
    ) -> zbus::Result<()>;
    #[zbus(signal)]
    async fn finished(emitter: &SignalEmitter<'_>, exit: u32, runtime: u32) -> zbus::Result<()>;
    #[zbus(signal)]
    async fn destroy(emitter: &SignalEmitter<'_>) -> zbus::Result<()>;
}

enum Role {
    Refresh,
    GetUpdates,
    Update { flags: u64, ids: Vec<String> },
}

/// Exit code and, for a failure, error code and text.
type End = Result<(), (u32, u32, &'static str)>;

impl Transaction {
    fn check_sender(&self, header: &Header<'_>) -> Result<(), TransactionError> {
        if header.sender().unwrap().as_str() == self.sender {
            Ok(())
        } else {
            Err(TransactionError::RefusedByPolicy(
                "sender does not match".into(),
            ))
        }
    }

    /// A transaction takes one request in its life.
    fn begin(&mut self, header: &Header<'_>, call: String) -> Result<(), TransactionError> {
        self.check_sender(header)?;
        if std::mem::replace(&mut self.used, true) {
            return Err(TransactionError::InvalidState("already used".into()));
        }
        self.world.lock().unwrap().calls.push(call);
        Ok(())
    }

    fn spawn(&self, connection: &Connection, header: &Header<'_>, role: Role) {
        let runner = Runner {
            emitter: SignalEmitter::new(connection, header.path().unwrap().to_owned())
                .unwrap()
                .into_owned(),
            connection: connection.clone(),
            world: self.world.clone(),
            cancel: self.cancel.clone(),
            release: self.release.clone(),
        };
        tokio::spawn(async move {
            // The test can close the connection in the middle.
            let _ = runner.run(role).await;
        });
    }
}

struct Runner {
    emitter: SignalEmitter<'static>,
    connection: Connection,
    world: Arc<Mutex<World>>,
    cancel: Arc<Notify>,
    release: Arc<Notify>,
}

impl Runner {
    async fn run(&self, role: Role) -> zbus::Result<()> {
        let changes_updates = !matches!(role, Role::GetUpdates);
        // `AllowCancel` is true without a signal: only changes are sent.
        let exit = match self.work(role).await? {
            Ok(()) => 1,
            Err((exit, code, details)) => {
                Transaction::error_code(&self.emitter, code, details).await?;
                exit
            }
        };
        Transaction::finished(&self.emitter, exit, 1).await?;
        Transaction::destroy(&self.emitter).await?;
        self.connection
            .object_server()
            .remove::<Transaction, _>(self.emitter.path())
            .await?;
        if changes_updates && exit == 1 {
            updates_changed(&self.connection).await;
        }
        Ok(())
    }

    async fn work(&self, role: Role) -> zbus::Result<End> {
        match role {
            Role::GetUpdates => {
                if self.world.lock().unwrap().lists_fail {
                    return Ok(Err((2, 4, "The package lists are broken")));
                }
                let updates = self.world.lock().unwrap().updates.clone();
                if updates.is_empty() {
                    invalidate(&self.world, &self.connection).await;
                } else {
                    // The severity is in the upper half, for updates only.
                    let encode = |(info, id, summary)| match info {
                        BLOCKED | NEW_DEPENDENCY => (info, id, summary),
                        _ => (info << 16 | info, id, summary),
                    };
                    let updates = updates.into_iter().map(encode).collect();
                    Transaction::packages(&self.emitter, updates).await?;
                }
                Ok(Ok(()))
            }
            Role::Refresh => {
                self.authorize().await?;
                if self.world.lock().unwrap().deny {
                    return Ok(Err((2, 48, "Failed to obtain authentication.")));
                }
                if self.phase(Phase::Refresh, 7).await? {
                    return Ok(Err((3, 17, "")));
                }
                {
                    let mut world = self.world.lock().unwrap();
                    world.seconds_since_refresh = 0;
                    let found = std::mem::take(&mut world.after_refresh);
                    world.updates.extend(found);
                }
                invalidate(&self.world, &self.connection).await;
                Ok(Ok(()))
            }
            Role::Update { flags, ids } => self.update(flags, ids).await,
        }
    }

    async fn update(&self, flags: u64, ids: Vec<String>) -> zbus::Result<End> {
        let only_download = flags & ONLY_DOWNLOAD != 0;
        if !only_download {
            self.authorize().await?;
        }
        {
            let world = self.world.lock().unwrap();
            // A download needs no authorization.
            if world.deny && !only_download {
                return Ok(Err((2, 48, "Failed to obtain authentication.")));
            }
            // Blocked and unknown packages are no candidates.
            let known = |id: &String| {
                let mut updates = world.updates.iter();
                updates.any(|(info, known, _)| known == id && *info != BLOCKED)
            };
            if !ids.iter().all(known) {
                return Ok(Err((2, 8, "Package id is not available")));
            }
        }
        if self.phase(Phase::Download, 8).await? {
            return Ok(Err((3, 17, "")));
        }
        if self.world.lock().unwrap().offline {
            return Ok(Err((2, 10, "Could not resolve the host")));
        }
        if self.world.lock().unwrap().unsigned && flags & ONLY_TRUSTED != 0 {
            return Ok(Err((
                2,
                50,
                "The following packages cannot be authenticated:\ntiny",
            )));
        }
        if only_download {
            self.world.lock().unwrap().prepared = Some(ids);
            offline_changed(&self.connection, "UpdatePrepared", true).await;
            return Ok(Ok(()));
        }
        self.set("AllowCancel", false).await?;
        self.phase(Phase::Install, 9).await?;
        let (restart, hit) = {
            let mut world = self.world.lock().unwrap();
            if world.does_nothing {
                return Ok(Ok(()));
            }
            world.updates.retain(|(_, id, _)| !ids.contains(id));
            let prepared = world.prepared.iter().flatten();
            let hit = prepared.into_iter().any(|id| ids.contains(id));
            (world.needs_restart, hit)
        };
        if hit {
            invalidate(&self.world, &self.connection).await;
        }
        if restart {
            Transaction::require_restart(&self.emitter, 4, &ids[0]).await?;
        }
        Ok(Ok(()))
    }

    /// `AllowCancel` stays true here, but a cancellation would abort the
    /// real daemon when polkit answers.
    async fn authorize(&self) -> zbus::Result<()> {
        let cancelled = self.phase(Phase::Authorization, 31).await?;
        assert!(!cancelled, "cancelled during the authorization");
        self.set("Status", 1u32).await
    }

    /// Goes through one phase and returns whether it was cancelled.
    async fn phase(&self, phase: Phase, status: u32) -> zbus::Result<bool> {
        self.set("Status", status).await?;
        self.set("Percentage", 50u32).await?;
        if self.world.lock().unwrap().hold != Some(phase) {
            return Ok(false);
        }
        tokio::select! {
            () = self.release.notified() => Ok(false),
            () = self.cancel.notified() => Ok(true),
        }
    }

    async fn set(&self, property: &str, value: impl Into<Variant<'_>>) -> zbus::Result<()> {
        fdo::Properties::properties_changed(
            &self.emitter,
            "org.freedesktop.PackageKit.Transaction".try_into()?,
            HashMap::from([(property, value.into())]),
            (&[]).into(),
        )
        .await
    }
}
