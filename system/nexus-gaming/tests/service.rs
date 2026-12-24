//! The whole service on private buses, with a computer made here and a stand-in
//! for PackageKit.

// Clippy's exception for tests does not cover the helper functions.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

mod support;

use std::os::unix::fs::MetadataExt;
use std::process::{Command, Stdio};
use std::time::Duration;

use futures_util::StreamExt;
use nexus_core::testing::packagekit::{FakePackageKit, Install};
use nexus_core::testing::{Process, TestBuses, assert_contract, eventually, wait_for_name};
use nexus_core::{Context, Dict};
use support::{Computer, PATH};

const SERVICE: &str = nexus_core::bus::SERVICE;
const ERROR: &str = "io.github.davidgelmann.Nexus1.Error";
const MISSING: [&str; 6] = [
    "steam-installer",
    "steam-devices",
    "gamemode",
    "mangohud",
    "mesa-vulkan-drivers:i386",
    "libnvidia-gl-580:i386",
];
const COMPLETE: &str = "steam-installer amd64 1:1.0.0.85~ds-2build1 installed\n\
    steam-devices all 1:1.0.0.85~ds-2build1 installed\n\
    gamemode amd64 1.8.2-2build1 installed\n\
    mangohud amd64 0.8.2~rc2-1 installed\n\
    mesa-vulkan-drivers i386 26.2.4-1ubuntu1 installed\n\
    libnvidia-gl-580 i386 580.95.05-0ubuntu1 installed\n";

#[zbus::proxy(
    interface = "io.github.davidgelmann.Nexus1.Gaming",
    default_service = "io.github.davidgelmann.Nexus1",
    default_path = "/io/github/davidgelmann/Nexus1/Gaming"
)]
trait Gaming {
    #[zbus(property(emits_changed_signal = "false"))]
    fn available(&self) -> zbus::Result<bool>;
    #[zbus(property(emits_changed_signal = "false"))]
    fn steam(&self) -> zbus::Result<Dict>;
    #[zbus(property(emits_changed_signal = "false"))]
    fn graphics(&self) -> zbus::Result<Vec<Dict>>;
    #[zbus(property(emits_changed_signal = "false"))]
    fn checks(&self) -> zbus::Result<Vec<Dict>>;
    #[zbus(property(emits_changed_signal = "false"))]
    fn jobs(&self) -> zbus::Result<Vec<Dict>>;
    fn refresh(&self) -> zbus::Result<()>;
    fn list_missing(&self) -> zbus::Result<Vec<String>>;
    fn install(&self) -> zbus::Result<String>;
    fn cancel_job(&self, job: &str) -> zbus::Result<()>;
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

struct Setup {
    buses: TestBuses,
    computer: Computer,
    gaming: GamingProxy<'static>,
    client: zbus::Connection,
    _context: Context,
}

impl Setup {
    async fn start(computer: Computer) -> Self {
        let buses = TestBuses::start();
        let context = buses.context().await;
        nexus_gaming::start_with(&context, computer.sources())
            .await
            .unwrap();
        let client = buses.client().await;
        let gaming = GamingProxy::new(&client).await.unwrap();
        Self {
            buses,
            computer,
            gaming,
            client,
            _context: context,
        }
    }

    /// Runs the checks again. Returns state and action of one of them.
    async fn check(&self, id: &str) -> (String, String) {
        self.gaming.refresh().await.unwrap();
        self.result(id).await
    }

    async fn result(&self, id: &str) -> (String, String) {
        let checks = self.gaming.checks().await.unwrap();
        let check = checks.iter().find(|check| text(check, "id") == id).unwrap();
        println!("{id}: {}", text(check, "message"));
        (text(check, "state"), text(check, "action"))
    }

    /// Installs and returns the arguments of `JobFinished`.
    async fn install(&self) -> (bool, String) {
        let mut finished = self.gaming.receive_job_finished().await.unwrap();
        let job = self.gaming.install().await.unwrap();
        let end = tokio::time::timeout(Duration::from_secs(20), finished.next())
            .await
            .expect("no JobFinished")
            .unwrap();
        let end = end.args().unwrap();
        assert_eq!(end.job, job);
        println!("{}: {}", end.error, end.message);
        (end.success, end.error.clone())
    }
}

fn text(dict: &Dict, key: &str) -> String {
    dict.get(key)
        .unwrap_or_else(|| panic!("no key {key}"))
        .try_clone()
        .unwrap()
        .try_into()
        .unwrap()
}

fn flag(dict: &Dict, key: &str) -> bool {
    (&dict[key]).try_into().unwrap()
}

fn pair(state: &str, action: &str) -> (String, String) {
    (state.to_owned(), action.to_owned())
}

fn error_name(error: &zbus::Error) -> String {
    match error {
        zbus::Error::MethodError(name, ..) => name.to_string(),
        other => panic!("not a method error: {other}"),
    }
}

#[tokio::test]
async fn follows_the_contract() {
    let setup = Setup::start(Computer::new()).await;
    assert_contract(
        &setup.client,
        SERVICE,
        PATH,
        include_str!("../../interfaces/io.github.davidgelmann.Nexus1.Gaming.xml"),
    )
    .await;
}

#[tokio::test]
async fn checks_once_by_itself() {
    let setup = Setup::start(Computer::new()).await;
    eventually("the first check", async || {
        setup.gaming.available().await.unwrap()
    })
    .await;
    let graphics = setup.gaming.graphics().await.unwrap();
    assert_eq!(graphics.len(), 1);
    let row = ["id", "vendor", "model", "driver", "driverVersion", "vulkan"]
        .map(|key| text(&graphics[0], key))
        .join("|");
    assert_eq!(
        row,
        "pci:0000:01:00.0|NVIDIA Corporation|AD102 [GeForce RTX 4090]|nvidia|580.95.05|1.4.354"
    );
    assert!(!flag(&graphics[0], "software"));
    let steam = setup.gaming.steam().await.unwrap();
    assert!(!flag(&steam, "installed"));
    assert_eq!(text(&steam, "source") + &text(&steam, "desktopId"), "");
    for (id, expected) in [
        ("graphics-driver", pair("good", "")),
        ("vulkan", pair("good", "")),
        ("vulkan-32bit", pair("problem", "install")),
        ("architecture-32bit", pair("good", "")),
        ("steam", pair("problem", "install")),
        ("ntsync", pair("advice", "restart")),
        ("memory-maps", pair("good", "")),
    ] {
        assert_eq!(setup.result(id).await, expected, "{id}");
    }
    assert_eq!(setup.gaming.list_missing().await.unwrap(), MISSING);
}

#[tokio::test]
async fn finds_steam() {
    let setup = Setup::start(Computer::new()).await;
    setup.computer.write(
        "flatpak-user/app/com.valvesoftware.Steam/current/active/metadata",
        "",
    );
    assert_eq!(setup.check("steam").await, pair("good", ""));
    let steam = setup.gaming.steam().await.unwrap();
    assert!(flag(&steam, "installed"));
    assert_eq!(text(&steam, "source"), "flatpak");
    assert_eq!(text(&steam, "desktopId"), "com.valvesoftware.Steam");
    assert_eq!(setup.gaming.list_missing().await.unwrap(), MISSING[1..4]);

    setup.computer.add_packages(COMPLETE);
    assert_eq!(setup.check("steam").await, pair("good", ""));
    let steam = setup.gaming.steam().await.unwrap();
    assert_eq!(text(&steam, "source"), "package");
    assert_eq!(text(&steam, "desktopId"), "steam");
    assert!(setup.gaming.list_missing().await.unwrap().is_empty());
}

#[tokio::test]
async fn notices_software_rendering() {
    let setup = Setup::start(Computer::new()).await;
    setup.computer.set_software_rendering();
    assert_eq!(setup.check("vulkan").await, pair("problem", ""));
    let graphics = setup.gaming.graphics().await.unwrap();
    assert!(flag(&graphics[0], "software"));
    assert_eq!(text(&graphics[0], "vulkan"), "1.4.354");

    setup.computer.remove_vulkan_drivers();
    assert_eq!(setup.check("vulkan").await, pair("problem", ""));
    let graphics = setup.gaming.graphics().await.unwrap();
    assert!(!flag(&graphics[0], "software"));
    assert_eq!(text(&graphics[0], "vulkan"), "");

    setup.computer.remove("vulkaninfo");
    assert_eq!(setup.check("vulkan").await, pair("unknown", ""));
}

#[tokio::test]
async fn follows_the_nvidia_driver() {
    let setup = Setup::start(Computer::new()).await;
    setup.computer.add_packages(COMPLETE);
    assert_eq!(setup.check("vulkan-32bit").await, pair("good", ""));
    // The packages were updated, the old module still runs.
    setup
        .computer
        .write("sys/module/nvidia/version", "580.82.07\n");
    assert_eq!(
        setup.check("graphics-driver").await,
        pair("problem", "restart")
    );
    assert_eq!(
        setup.result("vulkan-32bit").await,
        pair("problem", "restart")
    );

    setup.computer.write("packages", "");
    setup.computer.remove("sys/module/nvidia/version");
    setup.computer.bind("nouveau");
    assert_eq!(
        setup.check("graphics-driver").await,
        pair("advice", "install-driver")
    );
}

#[tokio::test]
async fn announces_only_changes() {
    let setup = Setup::start(Computer::new()).await;
    setup.gaming.refresh().await.unwrap();
    let mut announced = zbus::fdo::PropertiesProxy::builder(&setup.client)
        .destination(SERVICE)
        .path(PATH)
        .build()
        .await
        .unwrap()
        .receive_properties_changed()
        .await
        .unwrap();
    // Nothing changes here.
    setup.gaming.refresh().await.unwrap();
    setup.computer.write("dev/ntsync", "");
    setup.gaming.refresh().await.unwrap();
    let signal = tokio::time::timeout(Duration::from_secs(5), announced.next())
        .await
        .unwrap()
        .unwrap();
    let args = signal.args().unwrap();
    let changed: Vec<_> = args.changed_properties().keys().collect();
    assert_eq!(changed, [&"Checks"]);
    assert!(
        tokio::time::timeout(Duration::from_millis(100), announced.next())
            .await
            .is_err()
    );
}

#[tokio::test]
async fn is_not_available_without_dpkg() {
    let setup = Setup::start(Computer::new()).await;
    setup.gaming.refresh().await.unwrap();
    assert!(setup.gaming.available().await.unwrap());
    setup.computer.remove("dpkg-query");
    let expected = format!("{ERROR}.NotAvailable");
    let error = setup.gaming.refresh().await.unwrap_err();
    assert_eq!(error_name(&error), expected);
    let error = setup.gaming.list_missing().await.unwrap_err();
    assert_eq!(error_name(&error), expected);
    assert!(!setup.gaming.available().await.unwrap());
    assert!(setup.gaming.checks().await.unwrap().is_empty());
    assert!(!flag(&setup.gaming.steam().await.unwrap(), "installed"));
    assert_eq!(setup.install().await, (false, expected));
}

#[tokio::test]
async fn installs_what_is_missing() {
    let setup = Setup::start(Computer::new()).await;
    setup.gaming.refresh().await.unwrap();
    let system = setup.buses.system_client().await;
    let packagekit = FakePackageKit::start(&system, Install::Succeeds).await;
    let mut progress = setup.gaming.receive_job_progress().await.unwrap();
    // PackageKit does not change this list, so it changes before the end.
    setup.computer.write("dev/ntsync", "");
    assert_eq!(setup.install().await, (true, String::new()));
    let mut stages: Vec<String> = Vec::new();
    while let Ok(Some(signal)) =
        tokio::time::timeout(Duration::from_millis(100), progress.next()).await
    {
        stages.push(signal.args().unwrap().stage.clone());
    }
    stages.dedup();
    assert_eq!(
        stages,
        ["preparing", "authorizing", "downloading", "installing"]
    );
    let ids = [
        "steam-installer;580;amd64;ubuntu",
        "steam-devices;580;amd64;ubuntu",
        "gamemode;580;amd64;ubuntu",
        "mangohud;580;amd64;ubuntu",
        "mesa-vulkan-drivers;580;i386;ubuntu",
        "libnvidia-gl-580;580;i386;ubuntu",
    ];
    let log = packagekit.log();
    assert_eq!(log.installed, [(2, ids.map(str::to_owned).to_vec())]);
    assert!(log.interactive_hint && log.interactive_flag);
    // The end of a job starts a new check.
    eventually("the check after the job", async || {
        setup.result("ntsync").await == pair("good", "")
    })
    .await;

    // Nothing is left to do.
    setup.computer.add_packages(COMPLETE);
    assert_eq!(setup.install().await, (true, String::new()));
    assert_eq!(packagekit.log().installed.len(), 1);
}

#[tokio::test]
async fn reports_failures() {
    let setup = Setup::start(Computer::new()).await;
    // No PackageKit.
    assert_eq!(
        setup.install().await,
        (false, format!("{ERROR}.NotAvailable"))
    );
    let system = setup.buses.system_client().await;
    let _packagekit = FakePackageKit::start(&system, Install::Refused).await;
    assert_eq!(
        setup.install().await,
        (false, format!("{ERROR}.NotAuthorized"))
    );
}

#[tokio::test]
async fn cancels_a_download() {
    let setup = Setup::start(Computer::new()).await;
    let system = setup.buses.system_client().await;
    let packagekit = FakePackageKit::start(&system, Install::Downloads).await;
    let mut finished = setup.gaming.receive_job_finished().await.unwrap();
    let job = setup.gaming.install().await.unwrap();
    eventually("the download", async || {
        let jobs = setup.gaming.jobs().await.unwrap();
        jobs.iter().any(|job| text(job, "stage") == "downloading")
    })
    .await;
    let jobs = setup.gaming.jobs().await.unwrap();
    assert_eq!(text(&jobs[0], "id"), job);
    assert_eq!(text(&jobs[0], "kind"), "install");
    assert!(flag(&jobs[0], "cancellable"));
    let error = setup.gaming.install().await.unwrap_err();
    assert_eq!(error_name(&error), format!("{ERROR}.Busy"));

    setup.gaming.cancel_job(&job).await.unwrap();
    let end = tokio::time::timeout(Duration::from_secs(10), finished.next())
        .await
        .unwrap()
        .unwrap();
    assert_eq!(end.args().unwrap().error, format!("{ERROR}.Cancelled"));
    assert_eq!(packagekit.log().cancelled, 1);
    assert!(setup.gaming.jobs().await.unwrap().is_empty());
    let error = setup.gaming.cancel_job(&job).await.unwrap_err();
    assert_eq!(error_name(&error), format!("{ERROR}.NotFound"));
}

#[tokio::test]
async fn does_not_cancel_during_the_authorization() {
    let setup = Setup::start(Computer::new()).await;
    let system = setup.buses.system_client().await;
    let packagekit = FakePackageKit::start(&system, Install::Hangs).await;
    let job = setup.gaming.install().await.unwrap();
    eventually("the question", async || {
        let jobs = setup.gaming.jobs().await.unwrap();
        jobs.iter().any(|job| text(job, "stage") == "authorizing")
    })
    .await;
    setup.gaming.cancel_job(&job).await.unwrap();
    tokio::time::sleep(Duration::from_millis(300)).await;
    // PackageKit 1.3.4 would crash.
    assert_eq!(packagekit.log().cancelled, 0);
}

/// The real packages, polkit's stand-in that allows everything, and the real
/// PackageKit. It installs several hundred megabytes, see the README.
#[tokio::test]
#[ignore = "installs Steam, only for a container that is thrown away"]
async fn installs_with_the_real_packagekit() {
    assert!(std::path::Path::new("/.dockerenv").exists());
    assert_eq!(std::fs::metadata("/proc/self").unwrap().uid(), 0);
    let buses = TestBuses::start();
    let _polkit = buses
        .mock(
            "polkitd",
            "org.freedesktop.PolicyKit1",
            "{\"allow_unknown\": true}",
        )
        .await;
    let daemon = Command::new("/usr/libexec/packagekitd")
        .arg("--keep-environment")
        .env("DBUS_SYSTEM_BUS_ADDRESS", buses.system_address())
        .stdout(Stdio::null())
        .spawn()
        .expect("packagekitd is missing");
    let _daemon = Process(daemon);
    wait_for_name(&buses.system_client().await, "org.freedesktop.PackageKit").await;
    let context = buses.context().await;
    nexus_gaming::start(&context).await.unwrap();
    let client = buses.client().await;
    let gaming = GamingProxy::new(&client).await.unwrap();
    gaming.refresh().await.unwrap();
    print_checks(&gaming).await;
    let missing = gaming.list_missing().await.unwrap();
    println!("missing: {missing:?}");
    assert!(missing.contains(&"mesa-vulkan-drivers:i386".to_owned()));
    let mut progress = gaming.receive_job_progress().await.unwrap();
    let mut finished = gaming.receive_job_finished().await.unwrap();
    gaming.install().await.unwrap();
    let end = loop {
        tokio::select! {
            Some(signal) = progress.next() => {
                let args = signal.args().unwrap();
                println!("{} {}", args.stage, args.fraction);
            }
            Some(end) = finished.next() => break end,
        }
    };
    let end = end.args().unwrap();
    assert!(end.success, "{}: {}", end.error, end.message);
    gaming.refresh().await.unwrap();
    print_checks(&gaming).await;
    assert!(gaming.list_missing().await.unwrap().is_empty());
    assert!(flag(&gaming.steam().await.unwrap(), "installed"));
}

/// Prints what the service finds on the computer that runs the test.
#[tokio::test]
#[ignore = "shows the real computer, run it by hand"]
async fn real_computer() {
    let buses = TestBuses::start();
    let context = buses.context().await;
    nexus_gaming::start(&context).await.unwrap();
    let client = buses.client().await;
    let gaming = GamingProxy::new(&client).await.unwrap();
    gaming.refresh().await.unwrap();
    print_checks(&gaming).await;
    println!("missing: {:?}", gaming.list_missing().await.unwrap());
}

async fn print_checks(gaming: &GamingProxy<'_>) {
    println!("{:?}", gaming.steam().await.unwrap());
    println!("{:?}", gaming.graphics().await.unwrap());
    for check in gaming.checks().await.unwrap() {
        let [id, state, action, message] =
            ["id", "state", "action", "message"].map(|key| text(&check, key));
        println!("{id}: {state} [{action}] {message}");
    }
}
