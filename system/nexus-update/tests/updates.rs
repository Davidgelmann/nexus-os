//! The service against a mock PackageKit on private buses.
// clippy.toml allows this only inside of test functions, not in their helpers.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

mod support;

use std::os::unix::fs::PermissionsExt;
use std::path::{Path, PathBuf};
use std::time::Duration;

use futures_util::StreamExt;
use nexus_core::Context;
use nexus_core::bus::SERVICE;
use nexus_core::testing::{TestBuses, assert_contract, eventually};
use nexus_update::Options;
use support::packagekit::{BLOCKED, BUGFIX, NEW_DEPENDENCY, PackageKit, Phase, SECURITY, package};
use support::{Client, PATH, XML, error_name, text};
use tempfile::TempDir;

struct Setup {
    buses: TestBuses,
    folder: TempDir,
    client: Client,
    _context: Context,
}

/// Answers like apt-cache on Ubuntu for a fix that is in both archives.
const APT_CACHE: &str = "cat <<'END'\nfixed:\n  Installed: 1.0\n  Candidate: 2.0\n  Version table:\n     \
    2.0 500\n        500 http://archive.ubuntu.com/ubuntu resolute-updates/main amd64 Packages\n        \
    500 http://security.ubuntu.com/ubuntu resolute-security/main amd64 Packages\n *** 1.0 100\n        \
    100 /var/lib/dpkg/status\nEND\n";

fn write_program(path: &Path, script: &str) {
    // A new file replaces the old one, which can still be running.
    let new = path.with_extension("new");
    std::fs::write(&new, format!("#!/bin/sh\n{script}\n")).unwrap();
    std::fs::set_permissions(&new, PermissionsExt::from_mode(0o755)).unwrap();
    std::fs::rename(new, path).unwrap();
}

impl Setup {
    /// Starts the service, but no PackageKit.
    async fn new() -> Self {
        let folder = tempfile::tempdir().unwrap();
        Self::start(TestBuses::start(), folder, |_| {}).await
    }

    async fn start(buses: TestBuses, folder: TempDir, change: impl FnOnce(&mut Options)) -> Self {
        let apt_cache = folder.path().join("apt-cache");
        write_program(&apt_cache, APT_CACHE);
        // Prints the archives that the test puts into the file.
        let apt_get = folder.path().join("apt-get");
        let missing = folder.path().join("missing-archives");
        write_program(
            &apt_get,
            &format!("[ ! -e '{0}' ] || cat '{0}'", missing.display()),
        );
        let context = buses.context().await;
        let mut options = Options {
            reboot_required: folder.path().join("reboot-required"),
            apt_cache,
            apt_get,
            offline_results: folder.path().join("offline-results"),
            state_folder: Some(folder.path().join("state")),
            ..Options::default()
        };
        change(&mut options);
        nexus_update::start_with(&context, options).await.unwrap();
        let client = Client::new(&buses.client().await).await;
        Self {
            buses,
            folder,
            client,
            _context: context,
        }
    }

    /// Starts both and waits for the first list.
    async fn with(updates: Vec<(u32, String, String)>) -> (Self, PackageKit) {
        Self::new().await.fill(updates).await
    }

    /// Starts PackageKit and waits for the first list.
    async fn fill(self, updates: Vec<(u32, String, String)>) -> (Self, PackageKit) {
        let setup = self;
        let expected = updates.iter().filter(|u| u.0 != NEW_DEPENDENCY).count();
        let packagekit = setup.packagekit(updates).await;
        setup.wait_available().await;
        eventually("the first list", async || {
            setup.client.kinds().await.len() == expected
        })
        .await;
        (setup, packagekit)
    }

    async fn packagekit(&self, updates: Vec<(u32, String, String)>) -> PackageKit {
        PackageKit::start(self.buses.system_client().await, updates).await
    }

    async fn wait_available(&self) {
        eventually("Available", async || {
            self.client.proxy.available().await.unwrap()
        })
        .await;
    }

    async fn wait_prepared(&self, expected: bool) {
        eventually("OfflinePrepared", async || {
            self.client.proxy.offline_prepared().await.unwrap() == expected
        })
        .await;
    }

    /// Remembers over the end of the service that the user wants the updates.
    fn wish_file(&self) -> PathBuf {
        self.folder.path().join("state/keep-offline-updates")
    }

    fn reboot_file(&self) -> PathBuf {
        self.folder.path().join("reboot-required")
    }
}

fn pairs(expected: &[(&str, &str)]) -> Vec<(String, String)> {
    expected
        .iter()
        .map(|(name, kind)| ((*name).to_owned(), (*kind).to_owned()))
        .collect()
}

#[tokio::test]
async fn follows_the_contract_without_packagekit() {
    let setup = Setup::new().await;
    let client = setup.buses.client().await;
    assert_contract(&client, SERVICE, PATH, XML).await;
    let proxy = &setup.client.proxy;
    assert!(!proxy.available().await.unwrap());
    assert!(proxy.updates().await.unwrap().is_empty());
    assert_eq!(proxy.last_checked().await.unwrap(), 0);
    assert_eq!(error_name(proxy.check().await), "NotAvailable");
    assert_eq!(error_name(proxy.install().await), "NotAvailable");
    assert_eq!(error_name(proxy.prepare_offline().await), "NotAvailable");
    assert_eq!(error_name(proxy.cancel_offline().await), "NotAvailable");
    assert_eq!(error_name(proxy.cancel_job("7").await), "NotFound");
}

#[tokio::test]
async fn lists_updates_with_the_right_kind() {
    let (setup, _packagekit) = Setup::with(vec![
        package(BUGFIX, "plain"),
        package(BUGFIX, "fixed"),
        package(SECURITY, "marked"),
        package(BLOCKED, "stuck"),
        package(NEW_DEPENDENCY, "dependency"),
    ])
    .await;
    assert_eq!(
        setup.client.kinds().await,
        pairs(&[
            ("fixed", "security"),
            ("marked", "security"),
            ("plain", "bugfix"),
            ("stuck", "blocked"),
        ])
    );
    let updates = setup.client.proxy.updates().await.unwrap();
    assert_eq!(text(&updates[0], "version"), "2.0");
    assert_eq!(text(&updates[0], "architecture"), "amd64");
    assert_eq!(text(&updates[0], "summary"), "The fixed package");
}

#[tokio::test]
async fn follows_packagekit_as_it_stops_and_returns() {
    let (setup, packagekit) = Setup::with(vec![package(BUGFIX, "one")]).await;
    packagekit.stop().await;
    eventually("unavailable", async || {
        !setup.client.proxy.available().await.unwrap()
    })
    .await;
    assert!(setup.client.kinds().await.is_empty());
    let _packagekit = setup.packagekit(vec![package(BUGFIX, "two")]).await;
    eventually("the new list", async || {
        setup.client.kinds().await == pairs(&[("two", "bugfix")])
    })
    .await;
}

#[tokio::test]
async fn check_refreshes_and_reports_progress() {
    let (mut setup, packagekit) = Setup::with(vec![]).await;
    packagekit.world().after_refresh = vec![package(BUGFIX, "found")];
    let mut progress = setup.client.proxy.receive_job_progress().await.unwrap();
    let job = setup.client.proxy.check().await.unwrap();
    let (success, error, message) = setup.client.result(Some(&job)).await;
    assert!(success, "{error} {message}");
    // The state is up to date when the job ends.
    assert_eq!(setup.client.kinds().await, pairs(&[("found", "bugfix")]));
    assert!(setup.client.proxy.last_checked().await.unwrap() > 1_700_000_000);
    assert!(setup.client.proxy.jobs().await.unwrap().is_empty());
    loop {
        let signal = progress.next().await.unwrap();
        let args = signal.args().unwrap();
        assert_eq!(args.job, job);
        if args.stage == "refreshing" {
            break;
        }
    }
    let hints = packagekit.world().hints.concat();
    assert!(hints.contains(&"interactive=true".to_owned()), "{hints:?}");
}

#[tokio::test]
async fn install_leaves_out_what_is_blocked() {
    let (mut setup, packagekit) = Setup::with(vec![
        package(BUGFIX, "one"),
        package(BLOCKED, "stuck"),
        package(NEW_DEPENDENCY, "dependency"),
    ])
    .await;
    let job = setup.client.proxy.install().await.unwrap();
    assert!(setup.client.result(Some(&job)).await.0);
    assert_eq!(setup.client.kinds().await, pairs(&[("stuck", "blocked")]));
    let calls = packagekit.world().calls.join("\n");
    // 2 is the bit of only-trusted.
    assert!(
        calls.contains("UpdatePackages 2 [\"one;2.0;amd64;ubuntu-resolute-updates-main\"]"),
        "{calls}"
    );
    // Nothing is left that can be installed, which is a success too.
    let job = setup.client.proxy.install().await.unwrap();
    assert!(setup.client.result(Some(&job)).await.0);
    assert_eq!(packagekit.count("UpdatePackages"), 1);
}

#[tokio::test]
async fn refuses_untrusted_packages() {
    let (mut setup, packagekit) = Setup::with(vec![package(BUGFIX, "tiny")]).await;
    packagekit.world().unsigned = true;
    for offline in [false, true] {
        let proxy = &setup.client.proxy;
        let job = if offline {
            proxy.prepare_offline().await.unwrap()
        } else {
            proxy.install().await.unwrap()
        };
        let (success, error, message) = setup.client.result(Some(&job)).await;
        assert!(!success);
        assert_eq!(error, "Failed");
        assert!(message.contains("not signed by a trusted key"), "{message}");
        assert!(message.contains("tiny"), "{message}");
    }
    // One attempt each, both with only-trusted (2).
    let calls = packagekit.world().calls.clone();
    let updates: Vec<_> = calls
        .iter()
        .filter(|call| call.starts_with("UpdatePackages"))
        .collect();
    assert_eq!(updates.len(), 2, "{updates:?}");
    assert!(updates[0].starts_with("UpdatePackages 2 "));
    assert!(updates[1].starts_with("UpdatePackages 10 "));
}

#[tokio::test]
async fn runs_one_job_and_cancels_it() {
    let (mut setup, packagekit) = Setup::with(vec![package(BUGFIX, "one")]).await;
    packagekit.world().hold = Some(Phase::Refresh);
    let proxy = setup.client.proxy.clone();
    let (first, second) = tokio::join!(proxy.check(), proxy.check());
    let (job, refused) = if first.is_ok() {
        (first, second)
    } else {
        (second, first)
    };
    let job = job.unwrap();
    assert_eq!(error_name(refused), "Busy");
    assert_eq!(error_name(proxy.install().await), "Busy");
    assert_eq!(error_name(proxy.cancel_offline().await), "Busy");
    eventually("cancellable", async || {
        packagekit.count("RefreshCache") == 1 && setup.client.cancellable().await == Some(true)
    })
    .await;
    assert_eq!(error_name(proxy.cancel_job("999").await), "NotFound");
    proxy.cancel_job(&job).await.unwrap();
    let (success, error, _) = setup.client.result(Some(&job)).await;
    assert_eq!((success, error.as_str()), (false, "Cancelled"));
    assert_eq!(packagekit.count("Cancel"), 1);
    assert_eq!(error_name(proxy.cancel_job(&job).await), "NotFound");
}

#[tokio::test]
async fn waits_with_a_cancellation_until_polkit_has_answered() {
    let (mut setup, packagekit) = Setup::with(vec![package(BUGFIX, "one")]).await;
    packagekit.world().hold = Some(Phase::Authorization);
    let job = setup.client.proxy.install().await.unwrap();
    eventually("authorizing", async || {
        let jobs = setup.client.proxy.jobs().await.unwrap();
        jobs.first()
            .is_some_and(|job| text(job, "stage") == "authorizing")
    })
    .await;
    assert_eq!(setup.client.cancellable().await, Some(false));
    assert_eq!(
        error_name(setup.client.proxy.cancel_job(&job).await),
        "Busy"
    );
    packagekit.release();
    assert!(setup.client.result(Some(&job)).await.0);
    assert_eq!(packagekit.count("Cancel"), 0);
}

#[tokio::test]
async fn does_not_interrupt_an_installation() {
    let (mut setup, packagekit) = Setup::with(vec![package(BUGFIX, "one")]).await;
    packagekit.world().hold = Some(Phase::Install);
    let job = setup.client.proxy.install().await.unwrap();
    eventually("installing", async || {
        let jobs = setup.client.proxy.jobs().await.unwrap();
        jobs.first()
            .is_some_and(|job| text(job, "stage") == "installing")
    })
    .await;
    assert_eq!(setup.client.cancellable().await, Some(false));
    assert_eq!(
        error_name(setup.client.proxy.cancel_job(&job).await),
        "Busy"
    );
    packagekit.release();
    assert!(setup.client.result(Some(&job)).await.0);
    assert_eq!(packagekit.count("Cancel"), 0);
}

#[tokio::test]
async fn prepared_updates_survive_new_package_lists() {
    let (mut setup, packagekit) = Setup::with(vec![package(BUGFIX, "one")]).await;
    let job = setup.client.proxy.prepare_offline().await.unwrap();
    let result = setup.client.result(Some(&job)).await;
    assert!(result.0, "{result:?}");
    assert!(setup.client.proxy.offline_prepared().await.unwrap());

    // The daily `apt update` finds another package and drops the preparation.
    packagekit.world().updates.push(package(BUGFIX, "two"));
    packagekit.changed_by_apt().await;
    let result = setup.client.result(None).await;
    assert!(result.0, "{result:?}");
    setup.wait_prepared(true).await;
    assert_eq!(packagekit.world().prepared.as_ref().unwrap().len(), 2);
    let hints = packagekit.world().hints.last().cloned().unwrap();
    assert!(
        hints.contains(&"interactive=false".to_owned()),
        "background work must not ask for a password: {hints:?}"
    );

    // A second loss right after it waits, so that a loop is impossible.
    let downloads = packagekit.count("UpdatePackages");
    packagekit.changed_by_apt().await;
    setup.wait_prepared(false).await;

    // A check by the user does it at once, within its own job.
    packagekit.world().after_refresh = vec![package(BUGFIX, "three")];
    let job = setup.client.proxy.check().await.unwrap();
    assert!(setup.client.result(Some(&job)).await.0);
    assert!(setup.client.proxy.offline_prepared().await.unwrap());
    assert_eq!(packagekit.world().prepared.as_ref().unwrap().len(), 3);
    assert!(packagekit.world().triggered);
    assert_eq!(packagekit.count("UpdatePackages"), downloads + 1);
}

#[tokio::test]
async fn cancelled_offline_updates_stay_cancelled() {
    let (mut setup, packagekit) = Setup::with(vec![package(BUGFIX, "one")]).await;
    let job = setup.client.proxy.prepare_offline().await.unwrap();
    assert!(setup.client.result(Some(&job)).await.0);
    setup.client.proxy.cancel_offline().await.unwrap();
    assert!(!setup.client.proxy.offline_prepared().await.unwrap());
    assert!(!packagekit.world().triggered);

    let downloads = packagekit.count("UpdatePackages");
    let lists = packagekit.count("GetUpdates");
    packagekit.changed_by_apt().await;
    eventually("a new list", async || {
        packagekit.count("GetUpdates") > lists
    })
    .await;
    // A job after it proves that nothing else was started before.
    let job = setup.client.proxy.check().await.unwrap();
    assert!(setup.client.result(Some(&job)).await.0);
    assert_eq!(packagekit.count("UpdatePackages"), downloads);
    assert!(!setup.client.proxy.offline_prepared().await.unwrap());
}

#[tokio::test]
async fn nothing_to_prepare_is_an_error() {
    let (mut setup, _packagekit) = Setup::with(vec![]).await;
    let job = setup.client.proxy.prepare_offline().await.unwrap();
    let (success, error, _) = setup.client.result(Some(&job)).await;
    assert_eq!((success, error.as_str()), (false, "NotFound"));
}

#[tokio::test]
async fn reports_a_refused_authorization() {
    let (mut setup, packagekit) = Setup::with(vec![package(BUGFIX, "one")]).await;
    packagekit.world().deny = true;
    let refused = (false, "NotAuthorized");
    let job = setup.client.proxy.check().await.unwrap();
    let (success, error, _) = setup.client.result(Some(&job)).await;
    assert_eq!((success, error.as_str()), refused);
    let job = setup.client.proxy.install().await.unwrap();
    let (success, error, _) = setup.client.result(Some(&job)).await;
    assert_eq!((success, error.as_str()), refused);
    // The download is allowed, the trigger is not.
    let job = setup.client.proxy.prepare_offline().await.unwrap();
    let (success, error, _) = setup.client.result(Some(&job)).await;
    assert_eq!((success, error.as_str()), refused);
    assert_eq!(packagekit.count("Trigger"), 1);
    assert!(!setup.client.proxy.offline_prepared().await.unwrap());
    assert_eq!(
        error_name(setup.client.proxy.cancel_offline().await),
        "NotAuthorized"
    );
}

#[tokio::test]
async fn tells_when_a_restart_is_needed() {
    let (mut setup, packagekit) = Setup::with(vec![package(BUGFIX, "kernel")]).await;
    let required = async || setup.client.proxy.reboot_required().await.unwrap();
    assert!(!required().await);
    std::fs::write(setup.reboot_file(), "").unwrap();
    eventually("the file appears", required).await;
    std::fs::remove_file(setup.reboot_file()).unwrap();
    eventually("the file is gone", async || !required().await).await;

    packagekit.world().needs_restart = true;
    let job = setup.client.proxy.install().await.unwrap();
    assert!(setup.client.result(Some(&job)).await.0);
    assert!(setup.client.proxy.reboot_required().await.unwrap());
}

#[tokio::test]
async fn a_job_ends_when_packagekit_dies() {
    let (mut setup, packagekit) = Setup::with(vec![package(BUGFIX, "one")]).await;
    packagekit.world().hold = Some(Phase::Download);
    let job = setup.client.proxy.install().await.unwrap();
    eventually("downloading", async || {
        packagekit.count("UpdatePackages") == 1
    })
    .await;
    packagekit.stop().await;
    let (success, error, _) = setup.client.result(Some(&job)).await;
    assert_eq!((success, error.as_str()), (false, "NotAvailable"));
}

#[tokio::test]
async fn reacts_once_to_a_burst_and_is_silent_without_change() {
    let (setup, packagekit) = Setup::with(vec![package(BUGFIX, "one")]).await;
    let properties = zbus::fdo::PropertiesProxy::builder(&setup.buses.client().await)
        .destination(SERVICE)
        .path(PATH)
        .build()
        .await
        .unwrap();
    let mut changes = properties.receive_properties_changed().await.unwrap();
    let before = packagekit.count("GetUpdates");
    for _ in 0..50 {
        packagekit.updates_changed().await;
    }
    eventually("a new look", async || {
        packagekit.count("GetUpdates") > before
    })
    .await;
    packagekit.world().updates.push(package(BUGFIX, "two"));
    packagekit.updates_changed().await;
    // The lists that are announced, up to the changed one.
    let mut announced: Vec<usize> = vec![];
    while announced.last() != Some(&2) {
        let change = changes.next().await.unwrap();
        let args = change.args().unwrap();
        if let Some(updates) = args.changed_properties().get("Updates") {
            let updates = Vec::<nexus_core::Dict>::try_from(updates.try_to_owned().unwrap());
            announced.push(updates.unwrap().len());
        }
    }
    // The first list can still be on its way, but nothing comes twice.
    assert!(announced == [2] || announced == [1, 2], "{announced:?}");
    let looks = packagekit.count("GetUpdates") - before;
    assert!(looks < 10, "{looks} looks for 51 signals");
}

#[tokio::test]
async fn does_not_trust_an_empty_success() {
    let (mut setup, packagekit) =
        Setup::with(vec![package(BUGFIX, "one"), package(BUGFIX, "two")]).await;
    packagekit.world().does_nothing = true;
    let job = setup.client.proxy.install().await.unwrap();
    let (success, error, message) = setup.client.result(Some(&job)).await;
    assert_eq!((success, error.as_str()), (false, "Failed"));
    assert!(message.contains("one, two"), "{message}");

    // The installation works, but nobody can tell.
    packagekit.world().does_nothing = false;
    packagekit.world().hold = Some(Phase::Install);
    let job = setup.client.proxy.install().await.unwrap();
    eventually("installing", async || {
        let jobs = setup.client.proxy.jobs().await.unwrap();
        jobs.first()
            .is_some_and(|job| text(job, "stage") == "installing")
    })
    .await;
    packagekit.world().lists_fail = true;
    packagekit.release();
    let (success, error, message) = setup.client.result(Some(&job)).await;
    assert_eq!((success, error.as_str()), (false, "Failed"));
    assert!(message.contains("cannot find out"), "{message}");
}

#[tokio::test]
async fn does_not_trigger_without_the_archives() {
    let (mut setup, packagekit) = Setup::with(vec![package(BUGFIX, "one")]).await;
    let missing = setup.folder.path().join("missing-archives");
    std::fs::write(&missing, "'http://host/one_2.0_amd64.deb' one.deb 1 \n").unwrap();
    let job = setup.client.proxy.prepare_offline().await.unwrap();
    let (success, error, message) = setup.client.result(Some(&job)).await;
    assert_eq!((success, error.as_str()), (false, "Failed"));
    assert!(message.contains("one_2.0_amd64.deb"), "{message}");
    assert_eq!(packagekit.count("Trigger"), 0);
    assert!(!setup.client.proxy.offline_prepared().await.unwrap());

    // An archive in a local source is as good as a downloaded one.
    let archive = setup.folder.path().join("one.deb");
    let line = format!("'file:{}' one.deb 1 \n", archive.display());
    std::fs::write(&missing, line).unwrap();
    let job = setup.client.proxy.prepare_offline().await.unwrap();
    assert!(!setup.client.result(Some(&job)).await.0);
    std::fs::write(&archive, "").unwrap();
    let job = setup.client.proxy.prepare_offline().await.unwrap();
    let result = setup.client.result(Some(&job)).await;
    assert!(result.0, "{result:?}");
}

#[tokio::test]
async fn asks_again_after_a_refused_cancellation() {
    let (mut setup, packagekit) = Setup::with(vec![package(BUGFIX, "one")]).await;
    packagekit.world().hold = Some(Phase::Refresh);
    packagekit.world().refuse_cancel = true;
    let job = setup.client.proxy.check().await.unwrap();
    eventually("cancellable", async || {
        packagekit.count("RefreshCache") == 1 && setup.client.cancellable().await == Some(true)
    })
    .await;
    setup.client.proxy.cancel_job(&job).await.unwrap();
    let (success, error, _) = setup.client.result(Some(&job)).await;
    assert_eq!((success, error.as_str()), (false, "Cancelled"));
    assert_eq!(packagekit.count("Cancel"), 2);
}

/// Writes a D-Bus service file for PackageKit that runs the script.
fn activation(folder: &TempDir, script: &str) {
    let program = folder.path().join("packagekitd");
    let log = folder.path().join("starts");
    write_program(&program, &format!("echo >>'{}'\n{script}", log.display()));
    let services = folder.path().join("dbus-1/services");
    std::fs::create_dir_all(&services).unwrap();
    std::fs::write(
        services.join("org.freedesktop.PackageKit.service"),
        format!(
            "[D-BUS Service]\nName=org.freedesktop.PackageKit\nExec={}\n",
            program.display()
        ),
    )
    .unwrap();
}

fn starts(setup: &Setup) -> usize {
    std::fs::read_to_string(setup.folder.path().join("starts")).map_or(0, |log| log.lines().count())
}

#[tokio::test]
async fn keeps_trying_to_start_packagekit() {
    let folder = tempfile::tempdir().unwrap();
    activation(&folder, "exit 1");
    let buses = TestBuses::with_system_services(folder.path());
    let setup = Setup::start(buses, folder, |options| {
        options.retry_delay = Duration::from_millis(20);
    })
    .await;
    eventually("more attempts than for a broken list", async || {
        starts(&setup) > 5
    })
    .await;
    assert!(!setup.client.proxy.available().await.unwrap());
}

#[tokio::test]
async fn a_check_starts_packagekit() {
    let folder = tempfile::tempdir().unwrap();
    activation(&folder, "exit 1");
    let buses = TestBuses::with_system_services(folder.path());
    let mut setup = Setup::start(buses, folder, |options| {
        options.retry_delay = Duration::from_secs(3600);
    })
    .await;
    eventually("the failed start", async || starts(&setup) == 1).await;
    assert!(!setup.client.proxy.available().await.unwrap());
    assert_eq!(
        error_name(setup.client.proxy.install().await),
        "NotAvailable"
    );
    // This start works: the mock takes the name while the bus waits for it.
    activation(&setup.folder, "exec sleep 20");
    let job = setup.client.proxy.check().await.unwrap();
    eventually("the second start", async || starts(&setup) == 2).await;
    let _packagekit = setup.packagekit(vec![package(BUGFIX, "one")]).await;
    let result = setup.client.result(Some(&job)).await;
    assert!(result.0, "{result:?}");
    assert!(setup.client.proxy.available().await.unwrap());
}

#[tokio::test]
async fn restores_the_offline_update_when_the_network_is_back() {
    let folder = tempfile::tempdir().unwrap();
    let setup = Setup::start(TestBuses::start(), folder, |options| {
        options.restore_delay = Duration::from_millis(50);
    })
    .await;
    let (mut setup, packagekit) = setup.fill(vec![package(BUGFIX, "one")]).await;
    let job = setup.client.proxy.prepare_offline().await.unwrap();
    assert!(setup.client.result(Some(&job)).await.0);

    packagekit.world().offline = true;
    packagekit.changed_by_apt().await;
    for _ in 0..2 {
        let (success, error, _) = setup.client.result(None).await;
        assert_eq!((success, error.as_str()), (false, "Failed"));
    }
    packagekit.world().offline = false;
    setup.wait_prepared(true).await;

    // An unsigned package does not get better with time.
    packagekit.world().unsigned = true;
    packagekit.changed_by_apt().await;
    loop {
        let (success, _, message) = setup.client.result(None).await;
        if !success {
            assert!(message.contains("not signed"), "{message}");
            break;
        }
    }
    assert!(!setup.wish_file().exists());
}

#[tokio::test]
async fn remembers_the_offline_update_after_a_restart_of_the_service() {
    for fulfilled in [false, true] {
        let folder = tempfile::tempdir().unwrap();
        let wish = folder.path().join("state/keep-offline-updates");
        std::fs::create_dir_all(wish.parent().unwrap()).unwrap();
        std::fs::write(&wish, "").unwrap();
        if fulfilled {
            let made = std::fs::metadata(&wish).unwrap().modified().unwrap();
            let results = std::fs::File::create(folder.path().join("offline-results")).unwrap();
            results.set_modified(made + Duration::from_secs(5)).unwrap();
        }
        let setup = Setup::start(TestBuses::start(), folder, |_| {}).await;
        let (mut setup, packagekit) = setup.fill(vec![package(BUGFIX, "one")]).await;
        if fulfilled {
            // A job after it proves that nothing else was started before.
            let job = setup.client.proxy.check().await.unwrap();
            assert!(setup.client.result(Some(&job)).await.0);
            assert_eq!(packagekit.count("UpdatePackages"), 0);
            assert!(!wish.exists());
            continue;
        }
        setup.wait_prepared(true).await;
        assert!(wish.exists());
        // The last step of the job that prepared it can still run.
        eventually("no job", async || {
            setup.client.proxy.jobs().await.unwrap().is_empty()
        })
        .await;
        setup.client.proxy.cancel_offline().await.unwrap();
        assert!(!wish.exists());
    }
}

#[tokio::test]
async fn nothing_prepares_the_updates_behind_an_open_cancellation() {
    for refused in [false, true] {
        let (mut setup, packagekit) = Setup::with(vec![package(BUGFIX, "one")]).await;
        let job = setup.client.proxy.prepare_offline().await.unwrap();
        assert!(setup.client.result(Some(&job)).await.0);
        assert!(setup.wish_file().exists());
        packagekit.world().hold = Some(Phase::CancelOffline);
        packagekit.world().deny_cancel_offline = refused;
        let proxy = setup.client.proxy.clone();
        let cancellation = tokio::spawn(async move { proxy.cancel_offline().await });
        eventually("the password dialog", async || {
            packagekit.count("OfflineCancel") == 1
        })
        .await;
        assert_eq!(
            error_name(setup.client.proxy.cancel_offline().await),
            "Busy"
        );
        // The lists change while the dialog is open.
        let downloads = packagekit.count("UpdatePackages");
        packagekit.changed_by_apt().await;
        setup.wait_prepared(false).await;
        let job = setup.client.proxy.check().await.unwrap();
        assert!(setup.client.result(Some(&job)).await.0);
        assert_eq!(packagekit.count("UpdatePackages"), downloads);
        packagekit.release();
        let result = cancellation.await.unwrap();
        if refused {
            // The user still has what was there before.
            assert_eq!(error_name(result), "NotAuthorized");
            setup.wait_prepared(true).await;
            assert!(setup.wish_file().exists());
        } else {
            result.unwrap();
            let job = setup.client.proxy.check().await.unwrap();
            assert!(setup.client.result(Some(&job)).await.0);
            assert_eq!(packagekit.count("UpdatePackages"), downloads);
            assert!(!setup.wish_file().exists());
        }
    }
}
