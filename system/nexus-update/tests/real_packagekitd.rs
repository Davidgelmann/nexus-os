//! The service against the real packagekitd, polkitd and apt. These tests
//! change packages. `real-packagekitd.sh` prepares a throw-away container and
//! runs them in order.
// clippy.toml allows this only inside of test functions, not in their helpers.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

mod support;

use std::path::Path;
use std::process::Command;

use nexus_core::Context;
use nexus_core::testing::{TestBuses, eventually};
use support::{Client, text};
use zbus::Connection;

const WHY: &str = "run tests/real-packagekitd.sh, which sets up the container";

struct Setup {
    client: Client,
    system: Connection,
    _context: Context,
    _buses: TestBuses,
}

impl Setup {
    async fn new() -> Self {
        assert!(Path::new("/srv/nexus-test").exists(), "{WHY}");
        nexus_core::logging::init();
        let buses = TestBuses::start();
        let context = Context {
            session: buses.context().await.session,
            system: Connection::system().await.unwrap(),
        };
        nexus_update::start(&context).await.unwrap();
        let client = Client::new(&buses.client().await).await;
        eventually("Available", async || {
            client.proxy.available().await.unwrap()
        })
        .await;
        Self {
            client,
            system: Connection::system().await.unwrap(),
            _context: context,
            _buses: buses,
        }
    }

    async fn succeed(&mut self, job: zbus::Result<String>) {
        let job = job.unwrap();
        let (success, error, message) = self.client.result(Some(&job)).await;
        assert!(success, "{error}: {message}");
    }

    async fn call(&self, method: &str, argument: Option<&str>) {
        let name = Some("org.freedesktop.PackageKit");
        let path = "/org/freedesktop/PackageKit";
        match argument {
            Some(text) => {
                self.system
                    .call_method(name, path, name, method, &text)
                    .await
            }
            None => self.system.call_method(name, path, name, method, &()).await,
        }
        .unwrap();
    }

    async fn wait_prepared(&self, expected: bool) {
        eventually("OfflinePrepared", async || {
            self.client.proxy.offline_prepared().await.unwrap() == expected
        })
        .await;
    }
}

#[tokio::test]
#[ignore = "changes packages, see real-packagekitd.sh"]
async fn refuses_without_authorization() {
    let mut setup = Setup::new().await;
    assert_eq!(setup.client.proxy.last_checked().await.unwrap(), 0);
    let job = setup.client.proxy.check().await.unwrap();
    let (success, error, message) = setup.client.result(Some(&job)).await;
    assert_eq!(
        (success, error.as_str()),
        (false, "NotAuthorized"),
        "{message}"
    );
}

#[tokio::test]
#[ignore = "changes packages, see real-packagekitd.sh"]
async fn refuses_untrusted_packages() {
    let mut setup = Setup::new().await;
    eventually("the unsigned update", async || {
        let kinds = setup.client.kinds().await;
        kinds.iter().any(|(name, _)| name == "nexus-unsigned")
    })
    .await;
    let job = setup.client.proxy.install().await.unwrap();
    let (success, error, message) = setup.client.result(Some(&job)).await;
    assert_eq!((success, error.as_str()), (false, "Failed"));
    assert!(message.contains("not signed by a trusted key"), "{message}");
    assert!(message.contains("nexus-unsigned"), "{message}");
    let job = setup.client.proxy.prepare_offline().await.unwrap();
    let (success, _, message) = setup.client.result(Some(&job)).await;
    assert!(!success);
    assert!(message.contains("not signed by a trusted key"), "{message}");
    assert!(!setup.client.proxy.offline_prepared().await.unwrap());

    // Refreshing also reports the unsigned source.
    let job = setup.client.proxy.check().await.unwrap();
    let (success, _, message) = setup.client.result(Some(&job)).await;
    assert!(!success && message.contains("not signed"), "{message}");
}

#[tokio::test]
#[ignore = "changes packages, see real-packagekitd.sh"]
async fn prepares_and_restores_offline_updates() {
    let mut setup = Setup::new().await;
    let job = setup.client.proxy.check().await;
    setup.succeed(job).await;
    let expected = [("nexus-plain", "bugfix"), ("nexus-probe", "security")];
    let kinds = setup.client.kinds().await;
    let kinds: Vec<_> = kinds
        .iter()
        .map(|(n, k)| (n.as_str(), k.as_str()))
        .collect();
    assert_eq!(kinds, expected);
    assert!(setup.client.proxy.last_checked().await.unwrap() > 1_700_000_000);

    let job = setup.client.proxy.prepare_offline().await;
    setup.succeed(job).await;
    assert!(setup.client.proxy.offline_prepared().await.unwrap());

    // PackageKit ends when idle. That changes nothing for clients.
    setup.call("SuggestDaemonQuit", None).await;
    let bus = zbus::fdo::DBusProxy::new(&setup.system).await.unwrap();
    eventually("PackageKit ends", async || {
        let name = "org.freedesktop.PackageKit".try_into().unwrap();
        !bus.name_has_owner(name).await.unwrap()
    })
    .await;
    assert!(setup.client.proxy.available().await.unwrap());
    assert!(setup.client.proxy.offline_prepared().await.unwrap());

    // The call that apt's hook makes after `apt update`.
    setup.call("StateHasChanged", Some("cache-update")).await;
    let (success, error, message) = setup.client.result(None).await;
    assert!(success, "{error}: {message}");
    setup.wait_prepared(true).await;

    let job = setup.client.proxy.check().await;
    setup.succeed(job).await;
    assert!(setup.client.proxy.offline_prepared().await.unwrap());

    setup.client.proxy.cancel_offline().await.unwrap();
    assert!(!setup.client.proxy.offline_prepared().await.unwrap());
    assert!(std::fs::symlink_metadata("/system-update").is_err());

    // Leaves the update prepared for the next step of the script.
    let job = setup.client.proxy.prepare_offline().await;
    setup.succeed(job).await;
    assert!(std::fs::symlink_metadata("/system-update").is_ok());
}

#[tokio::test]
#[ignore = "changes packages, see real-packagekitd.sh"]
async fn installs_updates_now() {
    let mut setup = Setup::new().await;
    assert!(!setup.client.proxy.reboot_required().await.unwrap());
    let job = setup.client.proxy.check().await;
    setup.succeed(job).await;
    assert_eq!(setup.client.kinds().await.len(), 1);
    let job = setup.client.proxy.install().await;
    setup.succeed(job).await;
    assert!(setup.client.kinds().await.is_empty());
    assert!(setup.client.proxy.reboot_required().await.unwrap());
}

#[tokio::test]
#[ignore = "changes packages, see real-packagekitd.sh"]
async fn installs_ubuntu_updates() {
    let mut setup = Setup::new().await;
    // The download of the lists takes long enough to cancel it.
    let job = setup.client.proxy.check().await.unwrap();
    eventually("a cancellable download", async || {
        let jobs = setup.client.proxy.jobs().await.unwrap();
        jobs.first().is_some_and(|job| {
            text(job, "stage") == "refreshing" && bool::try_from(&*job["cancellable"]).unwrap()
        })
    })
    .await;
    setup.client.proxy.cancel_job(&job).await.unwrap();
    let (success, error, message) = setup.client.result(Some(&job)).await;
    assert_eq!((success, error.as_str()), (false, "Cancelled"), "{message}");

    let job = setup.client.proxy.check().await;
    setup.succeed(job).await;
    let updates = setup.client.proxy.updates().await.unwrap();
    for update in &updates {
        println!(
            "{} {} {}: {}",
            text(update, "name"),
            text(update, "version"),
            text(update, "architecture"),
            text(update, "kind")
        );
        // `apt list` knows the archives of the new version. A version that
        // is in the security archive must be shown as a security update.
        let list = Command::new("apt")
            .args(["list", "--upgradable", &text(update, "name")])
            .env("LC_ALL", "C")
            .output()
            .unwrap();
        let archives = String::from_utf8_lossy(&list.stdout).into_owned();
        if archives.contains("-security") && text(update, "kind") != "blocked" {
            assert_eq!(text(update, "kind"), "security", "{archives}");
        }
    }
    let job = setup.client.proxy.install().await;
    setup.succeed(job).await;
    let left = setup.client.kinds().await;
    assert!(left.iter().all(|(_, kind)| kind == "blocked"), "{left:?}");
}
