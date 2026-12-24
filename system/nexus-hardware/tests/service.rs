//! The whole service on private buses, with a sysfs tree made here, the
//! recorded output of `ubuntu-drivers` and stand-ins for two system services.

// Clippy's exception for tests does not cover the helper functions.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

mod support;

use std::os::unix::fs::MetadataExt;
use std::path::Path;
use std::process::{Command, Stdio};
use std::time::Duration;

use futures_util::StreamExt;
use nexus_core::testing::packagekit::{FakePackageKit, Install};
use nexus_core::testing::{Process, TestBuses, assert_contract, eventually, wait_for_name};
use nexus_core::{Context, Dict};
use support::{FakeHostname, Tree};

const SERVICE: &str = nexus_core::bus::SERVICE;
const PATH: &str = "/io/github/davidgelmann/Nexus1/Hardware";
const ERROR: &str = "io.github.davidgelmann.Nexus1.Error";
const DRIVER: &str = "nvidia-driver-580";
const MODULES: &str = "linux-modules-nvidia-580-generic";

#[zbus::proxy(
    interface = "io.github.davidgelmann.Nexus1.Hardware",
    default_service = "io.github.davidgelmann.Nexus1",
    default_path = "/io/github/davidgelmann/Nexus1/Hardware"
)]
trait Hardware {
    #[zbus(property)]
    fn summary(&self) -> zbus::Result<Dict>;
    #[zbus(property)]
    fn devices(&self) -> zbus::Result<Vec<Dict>>;
    fn refresh(&self) -> zbus::Result<()>;
    fn list_drivers(&self) -> zbus::Result<Vec<Dict>>;
    fn install_driver(&self, package: &str) -> zbus::Result<String>;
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
    tree: Tree,
    hardware: HardwareProxy<'static>,
    client: zbus::Connection,
    _context: Context,
}

async fn setup() -> Setup {
    let buses = TestBuses::start();
    let tree = Tree::new();
    start(buses, tree).await
}

async fn start(buses: TestBuses, tree: Tree) -> Setup {
    let context = buses.context().await;
    nexus_hardware::start_with(&context, tree.sources())
        .await
        .unwrap();
    let client = buses.client().await;
    let hardware = HardwareProxy::new(&client).await.unwrap();
    Setup {
        buses,
        tree,
        hardware,
        client,
        _context: context,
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

fn error_name(error: &zbus::Error) -> String {
    match error {
        zbus::Error::MethodError(name, ..) => name.to_string(),
        other => panic!("not a method error: {other}"),
    }
}

/// Starts an installation and waits for its end. Returns the stages, and the
/// arguments of the only `JobFinished`.
async fn install(hardware: &HardwareProxy<'_>, package: &str) -> (Vec<String>, bool, String) {
    let mut progress = hardware.receive_job_progress().await.unwrap();
    let mut finished = hardware.receive_job_finished().await.unwrap();
    let job = hardware.install_driver(package).await.unwrap();
    let end = tokio::time::timeout(Duration::from_secs(20), finished.next())
        .await
        .expect("no JobFinished")
        .unwrap();
    let end = end.args().unwrap();
    assert_eq!(end.job, job);
    println!("{}: {}", end.error, end.message);
    let mut stages: Vec<String> = Vec::new();
    // All of them were sent before JobFinished, so they are here already.
    while let Ok(Some(signal)) =
        tokio::time::timeout(Duration::from_millis(100), progress.next()).await
    {
        let args = signal.args().unwrap();
        assert!(args.fraction == -1.0 || (0.0..=1.0).contains(&args.fraction));
        if stages.last() != Some(&args.stage) {
            stages.push(args.stage.clone());
        }
    }
    (stages, end.success, end.error.clone())
}

#[tokio::test]
async fn follows_the_contract() {
    let setup = setup().await;
    assert_contract(
        &setup.client,
        SERVICE,
        PATH,
        include_str!("../../interfaces/io.github.davidgelmann.Nexus1.Hardware.xml"),
    )
    .await;
}

#[tokio::test]
async fn reads_the_summary_without_hostnamed() {
    let setup = setup().await;
    let summary = setup.hardware.summary().await.unwrap();
    assert_eq!(text(&summary, "hostname"), "fixture");
    assert_eq!(text(&summary, "vendor"), "Framework");
    // "To Be Filled By O.E.M." in the tree.
    assert_eq!(text(&summary, "model"), "");
    assert_eq!(text(&summary, "chassis"), "laptop");
    assert_eq!(text(&summary, "firmwareVersion"), "03.05");
    assert_eq!(text(&summary, "cpuModel"), "AMD Ryzen 7 7840U");
    assert_eq!(u32::try_from(&summary["cpuThreads"]).unwrap(), 2);
    assert_eq!(
        u64::try_from(&summary["memoryBytes"]).unwrap(),
        16_000_000 * 1024
    );
    assert_eq!(text(&summary, "architecture"), "x86_64");
    assert_eq!(text(&summary, "kernel"), "7.0.0-56-generic");
    assert_eq!(text(&summary, "virtualization"), "");
    assert_eq!(summary.len(), 11);
    assert!(
        !format!("{summary:?}{:?}", setup.hardware.devices().await).contains(support::SERIAL),
        "a serial number got out"
    );
}

#[tokio::test]
async fn follows_hostnamed() {
    let setup = setup().await;
    let system = setup.buses.system_client().await;
    // hostnamed starts after the service.
    let fake = FakeHostname::start(&system).await;
    eventually("summary from hostnamed", async || {
        text(&setup.hardware.summary().await.unwrap(), "hostname") == "from-hostnamed"
    })
    .await;
    let summary = setup.hardware.summary().await.unwrap();
    assert_eq!(text(&summary, "model"), "Laptop 13");
    assert_eq!(text(&summary, "chassis"), "convertible");
    // hostnamed has no firmware version here, so sysfs counts.
    assert_eq!(text(&summary, "firmwareVersion"), "03.05");
    fake.rename("renamed").await;
    eventually("new hostname", async || {
        text(&setup.hardware.summary().await.unwrap(), "hostname") == "renamed"
    })
    .await;
}

#[tokio::test]
async fn lists_devices() {
    let setup = setup().await;
    let devices = setup.hardware.devices().await.unwrap();
    let rows: Vec<_> = devices
        .iter()
        .map(|device| {
            ["id", "class", "vendor", "model", "driver", "bus"]
                .map(|key| text(device, key))
                .join("|")
        })
        .collect();
    assert_eq!(
        rows,
        [
            "pci:0000:00:14.0|usb-controller|Intel Corporation|0x7a60|xhci_hcd|pci",
            "pci:0000:00:1f.3|audio|Intel Corporation|0x7a50|snd_hda_intel|pci",
            "pci:0000:01:00.0|gpu|NVIDIA Corporation|AD102 [GeForce RTX 4090]||pci",
            "platform:fd580000.ethernet|network||fd580000.ethernet|bcmgenet|platform",
            "usb:1-1|storage|SanDisk|Ultra|usb-storage|usb",
            // Its interface is vendor-specific: only the network device tells.
            "usb:1-2|network|0x0bda|0x8153|r8152|usb",
            "usb:1-3|other|Logitech|HD Webcam|uvcvideo|usb",
        ]
    );
}

#[tokio::test]
async fn announces_only_changes() {
    let setup = setup().await;
    let properties = zbus::fdo::PropertiesProxy::builder(&setup.client)
        .destination(SERVICE)
        .path(PATH)
        .build()
        .await
        .unwrap();
    let mut announced = properties.receive_properties_changed().await.unwrap();
    // Nothing changes here.
    setup.hardware.refresh().await.unwrap();
    // The driver for the graphics card gets loaded.
    setup.tree.bind("0000:01:00.0", "nvidia");
    setup.hardware.refresh().await.unwrap();
    let signal = tokio::time::timeout(Duration::from_secs(5), announced.next())
        .await
        .unwrap()
        .unwrap();
    let args = signal.args().unwrap();
    let changed: Vec<_> = args.changed_properties().keys().collect();
    assert_eq!(changed, [&"Devices"]);
    assert!(
        tokio::time::timeout(Duration::from_millis(100), announced.next())
            .await
            .is_err()
    );
}

#[tokio::test]
async fn lists_drivers() {
    let setup = setup().await;
    let drivers = setup.hardware.list_drivers().await.unwrap();
    assert_eq!(drivers.len(), 12);
    let first = &drivers[0];
    assert_eq!(text(first, "package"), "nvidia-driver-620-open");
    assert_eq!(text(first, "device"), "AD102 [GeForce RTX 4090]");
    assert_eq!(text(first, "vendor"), "NVIDIA Corporation");
    assert!(flag(first, "recommended"));
    assert!(!flag(first, "free"));
    assert!(!flag(first, "installed"));
    // The real dpkg-query answers this. The tests need dbus-daemon anyway.
    let installed: Vec<_> = drivers
        .iter()
        .filter(|driver| flag(driver, "installed"))
        .map(|driver| text(driver, "package"))
        .collect();
    assert_eq!(installed, ["dbus-daemon"]);
}

#[tokio::test]
async fn says_so_when_ubuntu_drivers_is_missing() {
    let setup = setup().await;
    setup.tree.remove_tool();
    let error = setup.hardware.list_drivers().await.unwrap_err();
    assert_eq!(error_name(&error), format!("{ERROR}.NotAvailable"));
}

#[tokio::test]
async fn reports_apt_errors() {
    let setup = setup().await;
    setup
        .tree
        .write_tool("echo 'E:The package lists are broken'");
    let error = setup.hardware.list_drivers().await.unwrap_err();
    assert_eq!(error_name(&error), format!("{ERROR}.Failed"));
}

#[tokio::test]
async fn installs_the_driver_with_its_modules() {
    let setup = setup().await;
    let system = setup.buses.system_client().await;
    let packagekit = FakePackageKit::start(&system, Install::Succeeds).await;
    let (stages, success, error) = install(&setup.hardware, DRIVER).await;
    assert!(success, "{error}");
    assert_eq!(
        stages,
        ["preparing", "authorizing", "downloading", "installing"]
    );
    let log = packagekit.log();
    // Looked up before the installation and checked after it.
    assert_eq!(
        log.resolved,
        [
            [MODULES.to_owned(), DRIVER.to_owned()],
            [MODULES.to_owned(), DRIVER.to_owned()],
        ]
    );
    // Only trusted packages: 1 << 1.
    assert_eq!(
        log.installed,
        [(
            2,
            vec![
                format!("{MODULES};7.0;amd64;ubuntu"),
                format!("{DRIVER};580;amd64;ubuntu"),
            ]
        )]
    );
    assert!(
        log.interactive_hint,
        "PackageKit would not ask for a password"
    );
    assert!(log.interactive_flag);
}

#[tokio::test]
async fn does_not_trust_an_empty_success() {
    let setup = setup().await;
    let system = setup.buses.system_client().await;
    let _packagekit = FakePackageKit::start(&system, Install::DoesNothing).await;
    let (_, success, error) = install(&setup.hardware, DRIVER).await;
    assert!(!success);
    assert_eq!(error, format!("{ERROR}.Failed"));
}

#[tokio::test]
async fn reports_a_refused_authorization() {
    let setup = setup().await;
    let system = setup.buses.system_client().await;
    let _packagekit = FakePackageKit::start(&system, Install::Refused).await;
    let (_, success, error) = install(&setup.hardware, DRIVER).await;
    assert!(!success);
    assert_eq!(error, format!("{ERROR}.NotAuthorized"));
}

#[tokio::test]
async fn survives_the_end_of_packagekit() {
    let setup = setup().await;
    // Not running at all.
    let (_, success, error) = install(&setup.hardware, DRIVER).await;
    assert!(!success);
    assert_eq!(error, format!("{ERROR}.NotAvailable"));

    // It crashes during the installation.
    let system = setup.buses.system_client().await;
    let packagekit = FakePackageKit::start(&system, Install::Hangs).await;
    let mut finished = setup.hardware.receive_job_finished().await.unwrap();
    setup.hardware.install_driver(DRIVER).await.unwrap();
    eventually("installation starts", async || {
        !packagekit.log().installed.is_empty()
    })
    .await;
    // A second job has to wait.
    let error = setup.hardware.install_driver(DRIVER).await.unwrap_err();
    assert_eq!(error_name(&error), format!("{ERROR}.Busy"));
    system.close().await.unwrap();
    let end = finished.next().await.unwrap();
    assert_eq!(end.args().unwrap().error, format!("{ERROR}.NotAvailable"));

    // It is back.
    let system = setup.buses.system_client().await;
    let _packagekit = FakePackageKit::start(&system, Install::Succeeds).await;
    let (_, success, error) = install(&setup.hardware, DRIVER).await;
    assert!(success, "{error}");
}

#[tokio::test]
async fn installs_only_what_it_offers() {
    let setup = setup().await;
    let system = setup.buses.system_client().await;
    let packagekit = FakePackageKit::start(&system, Install::Succeeds).await;
    wait_for_name(&setup.client, SERVICE).await;
    // Nobody has asked for the list yet, so the job finds out.
    let (_, success, error) = install(&setup.hardware, "bash").await;
    assert!(!success);
    assert_eq!(error, format!("{ERROR}.InvalidArgument"));
    // Now the list is known.
    for package in ["bash", "", "--reinstall", "nvidia-driver-580;1;amd64;x"] {
        let error = setup.hardware.install_driver(package).await.unwrap_err();
        assert_eq!(
            error_name(&error),
            format!("{ERROR}.InvalidArgument"),
            "{package}"
        );
    }
    assert!(packagekit.log().resolved.is_empty());
}

#[tokio::test]
async fn returns_the_job_while_the_tool_still_runs() {
    let setup = setup().await;
    // The tool ends only when the test allows it.
    let gate = setup.tree.sources().sys.join("gate");
    setup.tree.write_tool(&format!(
        "until [ -e '{}' ]; do sleep 0.05; done",
        gate.display()
    ));
    let mut finished = setup.hardware.receive_job_finished().await.unwrap();
    let call = setup.hardware.install_driver(DRIVER);
    let job = tokio::time::timeout(Duration::from_secs(10), call)
        .await
        .expect("the call waits for the tool")
        .unwrap();
    let error = setup.hardware.install_driver(DRIVER).await.unwrap_err();
    assert_eq!(error_name(&error), format!("{ERROR}.Busy"));
    std::fs::write(gate, "").unwrap();
    // The tool offers nothing.
    let end = finished.next().await.unwrap();
    let end = end.args().unwrap();
    assert_eq!(end.job, job);
    assert_eq!(end.error, format!("{ERROR}.InvalidArgument"));
}

#[tokio::test]
async fn refuses_modules_that_secure_boot_would_block() {
    let setup = setup().await;
    let system = setup.buses.system_client().await;
    let packagekit = FakePackageKit::start(&system, Install::Succeeds).await;
    setup.tree.enable_secure_boot();
    // The recorded list has no ready modules for this one.
    let (_, success, error) = install(&setup.hardware, "nvidia-driver-595").await;
    assert!(!success);
    assert_eq!(error, format!("{ERROR}.Failed"));
    assert!(packagekit.log().installed.is_empty());
    // This one has signed modules.
    let (_, success, error) = install(&setup.hardware, DRIVER).await;
    assert!(success, "{error}");
}

/// The real PackageKit with its apt backend, on a private bus. This needs no
/// network and changes no package.
#[tokio::test]
async fn talks_to_the_real_packagekit() {
    if std::fs::metadata("/proc/self").unwrap().uid() != 0 {
        eprintln!("SKIPPED: packagekitd only runs as root");
        return;
    }
    let setup = setup().await;
    // Grants nothing.
    let _polkit = setup
        .buses
        .mock("polkitd", "org.freedesktop.PolicyKit1", "{}")
        .await;
    let daemon = Command::new("/usr/libexec/packagekitd")
        .arg("--keep-environment")
        .env("DBUS_SYSTEM_BUS_ADDRESS", setup.buses.system_address())
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .spawn()
        .expect("packagekitd is missing");
    let _daemon = Process(daemon);
    let system = setup.buses.system_client().await;
    wait_for_name(&system, "org.freedesktop.PackageKit").await;
    setup.tree.write_tool(
        "[ \"$1\" = devices ] || exit 0\n\
         echo '== device =='\n\
         echo 'driver   : dbus-daemon - distro free'\n\
         echo 'driver   : nexus-no-such-package - distro free'",
    );
    // Installed already, so there is nothing to do.
    let (_, success, error) = install(&setup.hardware, "dbus-daemon").await;
    assert!(success, "{error}");
    let (_, success, error) = install(&setup.hardware, "nexus-no-such-package").await;
    assert!(!success);
    assert_eq!(error, format!("{ERROR}.NotFound"));
}

/// Prints what the service finds on the computer that runs the test.
#[tokio::test]
#[ignore = "shows the real hardware, run it by hand"]
async fn real_inventory() {
    assert!(Path::new("/sys/class").exists());
    let buses = TestBuses::start();
    let context = buses.context().await;
    nexus_hardware::start(&context).await.unwrap();
    let client = buses.client().await;
    let hardware = HardwareProxy::new(&client).await.unwrap();
    hardware.refresh().await.unwrap();
    let print = |dict: &Dict| {
        let mut lines: Vec<_> = dict
            .iter()
            .map(|(key, value)| format!("{key}={value:?}"))
            .collect();
        lines.sort();
        println!("{}", lines.join(" "));
    };
    print(&hardware.summary().await.unwrap());
    hardware.devices().await.unwrap().iter().for_each(print);
    println!("{:?}", hardware.list_drivers().await);
}
