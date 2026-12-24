//! The D-Bus object with a mock of polkit, on private buses.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

mod common;

use std::collections::HashMap;
use std::time::Duration;

use common::Disk;
use futures_util::StreamExt;
use nexus_core::Dict;
use nexus_core::bus::{RECOVERY_PATH, RECOVERY_SERVICE};
use nexus_core::testing::{Process, TestBuses, assert_contract};
use nexus_recovery::engine::Engine;
use nexus_recovery::host::Host;
use nexus_recovery::service::Recovery;
use zbus::{Connection, proxy};

const CONTRACT: &str = include_str!("../../interfaces/io.github.davidgelmann.NexusRecovery1.xml");
const POLICY: &str = include_str!("../data/io.github.davidgelmann.NexusRecovery1.policy");
const ACTIONS: [&str; 3] = ["create", "delete", "restore"];

#[proxy(
    interface = "io.github.davidgelmann.NexusRecovery1",
    default_service = "io.github.davidgelmann.NexusRecovery1",
    default_path = "/io/github/davidgelmann/NexusRecovery1"
)]
trait Recovery1 {
    fn create_snapshot(&self, description: &str) -> zbus::Result<String>;
    fn delete_snapshot(&self, id: &str) -> zbus::Result<()>;
    fn restore_snapshot(&self, id: &str) -> zbus::Result<()>;
    fn cancel_restore(&self) -> zbus::Result<()>;
    #[zbus(property)]
    fn supported(&self) -> zbus::Result<bool>;
    #[zbus(property)]
    fn unsupported_reason(&self) -> zbus::Result<String>;
    #[zbus(property)]
    fn snapshots(&self) -> zbus::Result<Vec<Dict>>;
    #[zbus(property)]
    fn pending_restore(&self) -> zbus::Result<String>;
    #[zbus(property)]
    fn booted_snapshot(&self) -> zbus::Result<String>;
}

/// The service, a client of it and a client that controls the mock.
struct Setup {
    buses: TestBuses,
    client: Connection,
    recovery: Recovery,
    _polkit: Option<Process>,
}

impl Setup {
    async fn new(host: Host, polkit: bool) -> Self {
        let buses = TestBuses::start();
        let mock = match polkit {
            true => Some(
                buses
                    .mock("polkitd", "org.freedesktop.PolicyKit1", "{}")
                    .await,
            ),
            false => None,
        };
        let connection = buses.system_client().await;
        let recovery = Recovery::start(&connection, Engine::new(host))
            .await
            .unwrap();
        Self {
            client: buses.system_client().await,
            buses,
            recovery,
            _polkit: mock,
        }
    }

    async fn proxy(&self) -> Recovery1Proxy<'_> {
        Recovery1Proxy::new(&self.client).await.unwrap()
    }

    async fn allow(&self, actions: &[&str]) {
        let actions: Vec<_> = actions
            .iter()
            .map(|action| format!("{RECOVERY_SERVICE}.{action}"))
            .collect();
        self.buses
            .system_client()
            .await
            .call_method(
                Some("org.freedesktop.PolicyKit1"),
                "/org/freedesktop/PolicyKit1/Authority",
                Some("org.freedesktop.DBus.Mock"),
                "SetAllowed",
                &(actions,),
            )
            .await
            .unwrap();
    }
}

/// A computer without Btrfs, whatever the tests run on.
fn unsupported(folder: &tempfile::TempDir) -> Host {
    let mountinfo = folder.path().join("mountinfo");
    std::fs::write(&mountinfo, "30 1 8:2 / / rw - ext4 /dev/sda2 rw\n").unwrap();
    Host {
        mountinfo,
        cmdline: "/dev/null".into(),
        runtime: folder.path().join("run"),
        ..Host::system()
    }
}

#[track_caller]
fn error_name<T: std::fmt::Debug>(result: zbus::Result<T>) -> String {
    match result.unwrap_err() {
        zbus::Error::MethodError(name, ..) => name
            .as_str()
            .strip_prefix("io.github.davidgelmann.Nexus1.Error.")
            .unwrap_or(name.as_str())
            .to_owned(),
        other => panic!("{other:?}"),
    }
}

#[tokio::test]
async fn follows_the_contract_without_btrfs() {
    let folder = tempfile::tempdir().unwrap();
    let setup = Setup::new(unsupported(&folder), false).await;
    assert_contract(&setup.client, RECOVERY_SERVICE, RECOVERY_PATH, CONTRACT).await;
    let proxy = setup.proxy().await;
    assert!(!proxy.supported().await.unwrap());
    let reason = proxy.unsupported_reason().await.unwrap();
    assert!(reason.contains("ext4"), "{reason}");
    assert!(proxy.snapshots().await.unwrap().is_empty());
    assert_eq!(proxy.pending_restore().await.unwrap(), "");
    assert_eq!(proxy.booted_snapshot().await.unwrap(), "");
    // The reason comes before any password dialog, so polkit is not needed.
    assert_eq!(error_name(proxy.create_snapshot("x").await), "NotAvailable");
    assert_eq!(error_name(proxy.cancel_restore().await), "NotAvailable");
    for id in ["", "../@", "@", "20261223-231501/../../@"] {
        assert_eq!(
            error_name(proxy.delete_snapshot(id).await),
            "InvalidArgument"
        );
        assert_eq!(
            error_name(proxy.restore_snapshot(id).await),
            "InvalidArgument"
        );
    }
    assert_eq!(
        error_name(proxy.create_snapshot("a\nb").await),
        "InvalidArgument"
    );
}

#[tokio::test]
async fn every_method_needs_its_own_permission() {
    let Some(disk) = Disk::new() else { return };
    let setup = Setup::new(disk.host(), true).await;
    let proxy = setup.proxy().await;
    setup.allow(&["create"]).await;
    let id = proxy.create_snapshot("test").await.unwrap();

    let others = |allowed: &str| -> Vec<&str> {
        ACTIONS
            .into_iter()
            .filter(|action| *action != allowed)
            .collect()
    };
    setup.allow(&others("create")).await;
    assert_eq!(error_name(proxy.create_snapshot("").await), "NotAuthorized");
    setup.allow(&others("delete")).await;
    assert_eq!(
        error_name(proxy.delete_snapshot(&id).await),
        "NotAuthorized"
    );
    setup.allow(&others("restore")).await;
    assert_eq!(
        error_name(proxy.restore_snapshot(&id).await),
        "NotAuthorized"
    );
    assert_eq!(error_name(proxy.cancel_restore().await), "NotAuthorized");
    assert_eq!(disk.engine().refresh().snapshots.len(), 1);
}

#[tokio::test]
async fn without_polkit_nothing_is_allowed() {
    let Some(disk) = Disk::new() else { return };
    let setup = Setup::new(disk.host(), false).await;
    let proxy = setup.proxy().await;
    assert_eq!(error_name(proxy.create_snapshot("").await), "NotAvailable");
    assert!(disk.engine().refresh().snapshots.is_empty());
}

#[tokio::test]
async fn announces_changes_once() {
    let Some(disk) = Disk::new() else { return };
    let setup = Setup::new(disk.host(), true).await;
    setup.allow(&ACTIONS).await;
    let proxy = setup.proxy().await;
    assert!(proxy.supported().await.unwrap());
    let properties = zbus::fdo::PropertiesProxy::builder(&setup.client)
        .destination(RECOVERY_SERVICE)
        .path(RECOVERY_PATH)
        .build()
        .await
        .unwrap();
    let mut signals = properties.receive_properties_changed().await.unwrap();
    let mut next = async || -> Vec<String> {
        let signal = signals.next().await.unwrap();
        let arguments = signal.args().unwrap();
        let mut names: Vec<_> = arguments
            .changed_properties()
            .keys()
            .map(ToString::to_string)
            .collect();
        names.extend(
            arguments
                .invalidated_properties()
                .iter()
                .map(ToString::to_string),
        );
        names
    };

    let id = proxy.create_snapshot("Größe").await.unwrap();
    assert_eq!(next().await, ["Snapshots"]);
    let snapshots = proxy.snapshots().await.unwrap();
    let types: HashMap<_, _> = snapshots[0]
        .iter()
        .map(|(key, value)| (key.as_str(), value.value_signature().to_string()))
        .collect();
    assert_eq!(
        types,
        HashMap::from([
            ("id", "s".to_owned()),
            ("created", "x".to_owned()),
            ("kind", "s".to_owned()),
            ("description", "s".to_owned()),
        ])
    );

    // The update hook works in another process and tells the service. A refresh
    // without a change is silent, so the next signal is the one of the hook.
    setup.recovery.refresh().await.unwrap();
    disk.engine().create_for_update().unwrap().unwrap();
    setup.recovery.refresh().await.unwrap();
    assert_eq!(next().await, ["Snapshots"]);

    proxy.restore_snapshot(&id).await.unwrap();
    assert_eq!(next().await, ["Snapshots"]);
    assert_eq!(next().await, ["PendingRestore"]);
    assert_eq!(proxy.pending_restore().await.unwrap(), id);
    assert_eq!(error_name(proxy.delete_snapshot(&id).await), "Busy");
    proxy.cancel_restore().await.unwrap();
    assert_eq!(next().await, ["Snapshots"]);
    assert_eq!(next().await, ["PendingRestore"]);
    assert_eq!(error_name(proxy.cancel_restore().await), "NotFound");
    proxy.delete_snapshot(&id).await.unwrap();
    assert_eq!(next().await, ["Snapshots"]);
    assert_eq!(error_name(proxy.delete_snapshot(&id).await), "NotFound");
}

#[tokio::test]
async fn names_the_started_snapshot() {
    let Some(mut disk) = Disk::new() else { return };
    let id = disk.engine().create("").unwrap();
    disk.start_snapshot(id.as_str());
    let setup = Setup::new(disk.host(), false).await;
    let proxy = setup.proxy().await;
    assert_eq!(proxy.booted_snapshot().await.unwrap(), id.as_str());
}

#[tokio::test]
async fn properties_can_be_read_while_the_disk_is_busy() {
    let Some(disk) = Disk::new() else { return };
    let setup = Setup::new(disk.host(), false).await;
    let proxy = setup.proxy().await;
    // As another process does during its operation.
    let lock = std::fs::File::create(disk.path("run/lock")).unwrap();
    lock.lock().unwrap();
    let mut refresh = std::pin::pin!(setup.recovery.refresh());
    let read = async {
        let read = tokio::time::timeout(Duration::from_secs(20), proxy.snapshots());
        tokio::select! {
            // First, so that the refresh has begun when the property is read.
            biased;
            _ = &mut refresh => panic!("the refresh did not wait for the disk"),
            snapshots = read => snapshots.expect("the property hangs").unwrap(),
        }
    };
    assert!(read.await.is_empty());
    lock.unlock().unwrap();
    refresh.await.unwrap();
}

#[test]
fn the_policy_defines_the_actions_that_are_checked() {
    for action in ACTIONS {
        let line = format!("<action id=\"{RECOVERY_SERVICE}.{action}\">");
        assert!(POLICY.contains(&line), "{line}");
    }
    assert_eq!(POLICY.matches("<action ").count(), ACTIONS.len());
    // No action is ever allowed without a password.
    assert!(!POLICY.contains(">yes<"));
}
