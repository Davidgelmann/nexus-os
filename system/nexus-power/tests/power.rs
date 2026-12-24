//! The service against mock and real system services on private buses.
// Clippy only exempts functions marked as tests, not their helpers.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

use std::collections::{BTreeSet, HashMap};
use std::fs;
use std::process::{Command, Stdio};
use std::sync::{Arc, Mutex};

use futures_util::StreamExt;
use nexus_core::testing::{Process, TestBuses, assert_contract, eventually, wait_for_name};
use nexus_core::{Dict, dict};
use serde_json::json;
use tempfile::TempDir;
use tokio::sync::Notify;
use zbus::message::{Flags, Header};
use zbus::{Connection, MatchRule, MessageStream, OwnedVariant, Variant};

const SERVICE: &str = "io.github.davidgelmann.Nexus1";
const PATH: &str = "/io/github/davidgelmann/Nexus1/Power";
const INTERFACE: &str = "io.github.davidgelmann.Nexus1.Power";
const XML: &str = include_str!("../../interfaces/io.github.davidgelmann.Nexus1.Power.xml");

const UPOWER: &str = "org.freedesktop.UPower";
const UPOWER_PATH: &str = "/org/freedesktop/UPower";
const PROFILES: &str = "org.freedesktop.UPower.PowerProfiles";
const PROFILES_PATH: &str = "/org/freedesktop/UPower/PowerProfiles";
const LOGIND: &str = "org.freedesktop.login1";
const LOGIND_PATH: &str = "/org/freedesktop/login1";
const MANAGER: &str = "org.freedesktop.login1.Manager";
const SESSION_PATH: &str = "/org/freedesktop/login1/session/auto";
const MOCK: &str = "org.freedesktop.DBus.Mock";

struct Fixture {
    buses: TestBuses,
    client: Connection,
    system: Connection,
    backlights: TempDir,
    changed: Arc<Notify>,
}

impl Fixture {
    /// Starts the service on `buses`, after the mocks that the test wants.
    async fn start(buses: TestBuses, backlights: TempDir) -> Self {
        let changed = Arc::new(Notify::new());
        let context = buses.context().await;
        nexus_power::start_with(&context, backlights.path(), changed.clone())
            .await
            .unwrap();
        Self {
            client: buses.client().await,
            system: buses.system_client().await,
            buses,
            backlights,
            changed,
        }
    }

    async fn get(&self, property: &str) -> OwnedVariant {
        let reply = self
            .client
            .call_method(
                Some(SERVICE),
                PATH,
                Some("org.freedesktop.DBus.Properties"),
                "Get",
                &(INTERFACE, property),
            )
            .await
            .unwrap();
        reply.body().deserialize().unwrap()
    }

    async fn becomes<'a>(&self, property: &str, expected: impl Into<Variant<'a>>) {
        let expected = nexus_core::dict::value(expected);
        eventually(&format!("{property} is {expected:?}"), async || {
            self.get(property).await == expected
        })
        .await;
    }

    async fn set<'a>(&self, property: &str, value: impl Into<Variant<'a>>) -> Result<(), String> {
        let value: Variant<'_> = value.into();
        self.client
            .call_method(
                Some(SERVICE),
                PATH,
                Some("org.freedesktop.DBus.Properties"),
                "Set",
                &(INTERFACE, property, value),
            )
            .await
            .map(drop)
            .map_err(error_name)
    }

    async fn perform(&self, action: &str) -> Result<(), String> {
        self.client
            .call_method(Some(SERVICE), PATH, Some(INTERFACE), "Perform", &action)
            .await
            .map(drop)
            .map_err(error_name)
    }

    /// The property changes that the service announces from now on.
    async fn changes(&self) -> Changes {
        let rule = MatchRule::builder()
            .msg_type(zbus::message::Type::Signal)
            .path(PATH)
            .member("PropertiesChanged")
            .build()
            .unwrap();
        let stream = MessageStream::for_match_rule(rule, &self.client, None);
        Changes(stream.await.unwrap())
    }

    /// Another program changes the brightness.
    fn change_level(&self, device: &str, level: u32) {
        let path = self.backlights.path().join(device);
        fs::write(path.join("new"), format!("{level}\n")).unwrap();
        fs::rename(path.join("new"), path.join("brightness")).unwrap();
    }

    fn level(&self, device: &str) -> String {
        let path = self.backlights.path().join(device).join("brightness");
        fs::read_to_string(path).unwrap()
    }
}

struct Changes(MessageStream);

impl Changes {
    async fn next(&mut self) -> Dict {
        let wait = tokio::time::timeout(std::time::Duration::from_secs(10), self.0.next());
        let message = wait.await.expect("no signal").unwrap().unwrap();
        let (interface, changed, _): (String, Dict, Vec<String>) =
            message.body().deserialize().unwrap();
        assert_eq!(interface, INTERFACE);
        changed
    }
}

fn error_name(error: zbus::Error) -> String {
    match error {
        zbus::Error::MethodError(name, _, _) => name
            .strip_prefix("io.github.davidgelmann.Nexus1.Error.")
            .unwrap_or_else(|| panic!("{name} is not in the contract"))
            .to_owned(),
        other => panic!("unexpected error {other:?}"),
    }
}

fn failure(name: &str) -> Result<(), String> {
    Err(name.to_owned())
}

/// Calls a method of a mock.
macro_rules! control {
    ($fixture:expr, $name:expr, $path:expr, $interface:expr, $method:expr, $body:expr) => {
        $fixture
            .system
            .call_method(Some($name), $path, Some($interface), $method, $body)
            .await
            .unwrap()
    };
}

fn add_backlight(root: &TempDir, name: &str, kind: &str, max: u32, level: u32) {
    let path = root.path().join(name);
    fs::create_dir(&path).unwrap();
    fs::write(path.join("type"), format!("{kind}\n")).unwrap();
    fs::write(path.join("max_brightness"), format!("{max}\n")).unwrap();
    fs::write(path.join("brightness"), format!("{level}\n")).unwrap();
}

async fn mock_logind(buses: &TestBuses, parameters: serde_json::Value) -> Process {
    buses.mock("logind", LOGIND, &parameters.to_string()).await
}

/// Lets the mock of logind write brightness files, as the real one does. Files
/// are replaced as a whole, because sysfs never shows half of a value either.
async fn allow_brightness(system: &Connection, backlights: &TempDir) {
    let code = format!(
        "import os\nfile = '{}/' + args[1] + '/brightness'\n\
         with open(file + '.new', 'w') as new: new.write(str(args[2]))\n\
         os.replace(file + '.new', file)",
        backlights.path().display()
    );
    let methods = vec![("SetBrightness", "ssu", "", code.as_str())];
    let body = (
        SESSION_PATH,
        "org.freedesktop.login1.Session",
        HashMap::<&str, Variant<'_>>::new(),
        methods,
    );
    system
        .call_method(Some(LOGIND), LOGIND_PATH, Some(MOCK), "AddObject", &body)
        .await
        .unwrap();
}

#[tokio::test]
async fn follows_the_contract_without_any_service() {
    let fixture = Fixture::start(TestBuses::start(), tempfile::tempdir().unwrap()).await;
    assert_contract(&fixture.client, SERVICE, PATH, XML).await;
    for property in ["Available", "HasBattery", "OnBattery", "HasBacklight"] {
        assert_eq!(fixture.get(property).await, OwnedVariant::from(false));
    }
    fixture.becomes("State", "unknown").await;
    fixture.becomes("Profile", "").await;
    fixture.becomes("Actions", Vec::<String>::new()).await;
    let missing = failure("NotAvailable");
    assert_eq!(fixture.set("Brightness", 0.5).await, missing);
    assert_eq!(fixture.set("Profile", "balanced").await, missing);
    assert_eq!(fixture.perform("suspend").await, missing);
    assert_eq!(fixture.perform("halt").await, failure("InvalidArgument"));
}

async fn mock_batteries(fixture: &Fixture) {
    let display = (
        2u32, 2u32, 61.5f64, 30.0f64, 50.0f64, 9.0f64, 7200i64, 0i64, true, "", 1u32,
    );
    control!(
        fixture,
        UPOWER,
        UPOWER_PATH,
        MOCK,
        "SetupDisplayDevice",
        &display
    );
    let battery = ("battery_BAT0", "Main", 61.5f64, 7200i64);
    control!(
        fixture,
        UPOWER,
        UPOWER_PATH,
        MOCK,
        "AddDischargingBattery",
        &battery
    );
    control!(
        fixture,
        UPOWER,
        UPOWER_PATH,
        MOCK,
        "AddAC",
        &("line_power_AC", "Mains")
    );
}

#[tokio::test]
async fn shows_batteries_and_survives_a_restart() {
    let buses = TestBuses::start();
    let mock = buses.mock("upower", UPOWER, r#"{"OnBattery": true}"#).await;
    let fixture = Fixture::start(buses, tempfile::tempdir().unwrap()).await;
    fixture.becomes("Available", true).await;
    fixture.becomes("OnBattery", true).await;
    fixture.becomes("HasBattery", false).await;

    mock_batteries(&fixture).await;
    let battery = || {
        dict! {
            "id" => "battery_BAT0", "kind" => "battery", "model" => "Main",
            "percentage" => 61.5, "state" => "discharging", "system" => true,
        }
    };
    fixture.becomes("Devices", vec![battery()]).await;
    fixture.becomes("HasBattery", true).await;
    fixture.becomes("Percentage", 61.5).await;
    fixture.becomes("State", "discharging").await;
    fixture.becomes("SecondsToEmpty", 7200i64).await;
    fixture.becomes("SecondsToFull", 0i64).await;

    // A mouse comes and goes.
    let mouse = "/org/freedesktop/UPower/devices/mouse_1";
    let properties = dict! {
        "Type" => 5u32, "State" => 2u32, "Percentage" => 20.0, "Model" => "Mouse",
        "IsPresent" => true, "PowerSupply" => false,
    };
    let no_methods: Vec<(&str, &str, &str, &str)> = Vec::new();
    let body = (
        mouse,
        "org.freedesktop.UPower.Device",
        properties,
        no_methods,
    );
    control!(fixture, UPOWER, UPOWER_PATH, MOCK, "AddObject", &body);
    let path = zbus::ObjectPath::try_from(mouse).unwrap();
    let added = (
        "org.freedesktop.UPower",
        "DeviceAdded",
        "o",
        vec![Variant::from(path.clone())],
    );
    control!(fixture, UPOWER, UPOWER_PATH, MOCK, "EmitSignal", &added);
    let expected = dict! {
        "id" => "mouse_1", "kind" => "mouse", "model" => "Mouse",
        "percentage" => 20.0, "state" => "discharging", "system" => false,
    };
    fixture.becomes("Devices", vec![battery(), expected]).await;
    control!(fixture, UPOWER, UPOWER_PATH, MOCK, "RemoveDevice", &path);
    fixture.becomes("Devices", vec![battery()]).await;

    drop(mock);
    fixture.becomes("Available", false).await;
    fixture.becomes("Devices", Vec::<Dict>::new()).await;
    fixture.becomes("HasBattery", false).await;
    let _mock = fixture.buses.mock("upower", UPOWER, "{}").await;
    fixture.becomes("Available", true).await;
    mock_batteries(&fixture).await;
    fixture.becomes("Percentage", 61.5).await;
    fixture.becomes("OnBattery", false).await;
}

#[tokio::test]
async fn announces_only_real_changes_in_one_signal() {
    let buses = TestBuses::start();
    let _mock = buses.mock("upower", UPOWER, "{}").await;
    let fixture = Fixture::start(buses, tempfile::tempdir().unwrap()).await;
    fixture.becomes("Available", true).await;
    let mut changes = fixture.changes().await;

    // Eleven signals of UPower without news about batteries of the computer.
    let empty = (
        0u32, 0u32, 0.0f64, 0.0f64, 0.0f64, 0.0f64, 0i64, 0i64, false, "", 1u32,
    );
    control!(
        fixture,
        UPOWER,
        UPOWER_PATH,
        MOCK,
        "SetupDisplayDevice",
        &empty
    );
    // The next one changes one property that matters. Any signal for the
    // eleven would come before it.
    let on_battery = dict! { "OnBattery" => true };
    control!(
        fixture,
        UPOWER,
        UPOWER_PATH,
        MOCK,
        "UpdateProperties",
        &(UPOWER, on_battery)
    );
    assert_eq!(changes.next().await, dict! { "OnBattery" => true });

    // Eleven signals with news in one call lead to one state. The burst can be
    // split when the machine is slow, so only the sum is certain.
    let display = (
        2u32, 1u32, 40.0f64, 30.0f64, 50.0f64, 9.0f64, 0i64, 600i64, true, "", 1u32,
    );
    control!(
        fixture,
        UPOWER,
        UPOWER_PATH,
        MOCK,
        "SetupDisplayDevice",
        &display
    );
    let mut seen = BTreeSet::new();
    let all = ["HasBattery", "Percentage", "SecondsToFull", "State"];
    while seen.len() < all.len() {
        seen.extend(changes.next().await.into_keys());
    }
    assert_eq!(seen, all.map(str::to_owned).into());
}

#[tokio::test]
async fn switches_profiles_and_survives_a_restart() {
    let buses = TestBuses::start();
    let template = "upower_power_profiles_daemon";
    let mock = buses.mock(template, PROFILES, "{}").await;
    let fixture = Fixture::start(buses, tempfile::tempdir().unwrap()).await;
    let all = vec!["power-saver", "balanced", "performance"];
    fixture.becomes("Profiles", all.clone()).await;
    fixture.becomes("Profile", "balanced").await;
    // UPower is another service and still missing.
    fixture.becomes("Available", false).await;

    let mut changes = fixture.changes().await;
    assert_eq!(fixture.set("Profile", "performance").await, Ok(()));
    assert_eq!(
        fixture.get("Profile").await,
        nexus_core::dict::value("performance")
    );
    assert_eq!(changes.next().await, dict! { "Profile" => "performance" });
    for wrong in ["", "turbo", "Balanced"] {
        assert_eq!(
            fixture.set("Profile", wrong).await,
            failure("InvalidArgument")
        );
    }

    // Another program switches.
    let other = dict! { "ActiveProfile" => "power-saver" };
    control!(
        fixture,
        PROFILES,
        PROFILES_PATH,
        MOCK,
        "UpdateProperties",
        &(PROFILES, other)
    );
    // zbus announces a successful Set. The watcher can do so first if it reads
    // the new value before the setter does, so allow a repetition.
    let mut change = changes.next().await;
    while change == (dict! { "Profile" => "performance" }) {
        change = changes.next().await;
    }
    assert_eq!(change, dict! { "Profile" => "power-saver" });

    drop(mock);
    fixture.becomes("Profiles", Vec::<String>::new()).await;
    fixture.becomes("Profile", "").await;
    assert_eq!(
        fixture.set("Profile", "balanced").await,
        failure("NotAvailable")
    );
    let _mock = fixture.buses.mock(template, PROFILES, "{}").await;
    fixture.becomes("Profiles", all).await;
    fixture.becomes("Profile", "balanced").await;
}

#[tokio::test]
async fn offers_and_runs_only_allowed_actions() {
    let buses = TestBuses::start();
    let answers = json!({
        "CanSuspend": "yes", "CanHibernate": "na", "CanReboot": "challenge", "CanPowerOff": "no",
    });
    let mock = mock_logind(&buses, answers).await;
    let fixture = Fixture::start(buses, tempfile::tempdir().unwrap()).await;
    fixture.becomes("Actions", vec!["suspend", "reboot"]).await;

    assert_eq!(fixture.perform("suspend").await, Ok(()));
    assert_eq!(fixture.perform("reboot").await, Ok(()));
    assert_eq!(fixture.perform("hibernate").await, failure("NotAvailable"));
    assert_eq!(fixture.perform("power-off").await, failure("NotAvailable"));
    assert_eq!(
        fixture.perform("PowerOff").await,
        failure("InvalidArgument")
    );
    for (method, count) in [
        ("Suspend", 1),
        ("Reboot", 1),
        ("Hibernate", 0),
        ("PowerOff", 0),
    ] {
        let reply = control!(
            fixture,
            LOGIND,
            LOGIND_PATH,
            MOCK,
            "GetMethodCalls",
            &method
        );
        let calls: Vec<(u64, Vec<OwnedVariant>)> = reply.body().deserialize().unwrap();
        assert_eq!(calls.len(), count, "{method}");
        // The argument allows a password prompt.
        assert!(calls.iter().all(|(_, args)| args[..] == [true.into()]));
    }

    // An inhibitor blocks suspend. logind announces inhibitors.
    let blocked = (MANAGER, "CanSuspend", "", "s", "ret = 'inhibitor-blocked'");
    control!(fixture, LOGIND, LOGIND_PATH, MOCK, "AddMethod", &blocked);
    let news = dict! { "BlockInhibited" => "sleep" };
    let property = (MANAGER, "BlockInhibited", Variant::from(""));
    control!(fixture, LOGIND, LOGIND_PATH, MOCK, "AddProperty", &property);
    control!(
        fixture,
        LOGIND,
        LOGIND_PATH,
        MOCK,
        "UpdateProperties",
        &(MANAGER, news)
    );
    fixture.becomes("Actions", vec!["reboot"]).await;

    // Without a signal, Perform still notices.
    let refused = (MANAGER, "CanReboot", "", "s", "ret = 'no'");
    control!(fixture, LOGIND, LOGIND_PATH, MOCK, "AddMethod", &refused);
    assert_eq!(fixture.perform("reboot").await, failure("NotAvailable"));
    assert!(fixture.get("Actions").await == nexus_core::dict::value(Vec::<String>::new()));

    drop(mock);
    eventually("logind is gone", async || {
        fixture.perform("suspend").await == failure("NotAvailable")
    })
    .await;
    let _mock = mock_logind(&fixture.buses, json!({})).await;
    let all = vec!["suspend", "hibernate", "reboot", "power-off"];
    fixture.becomes("Actions", all).await;
}

#[tokio::test]
async fn reports_errors_of_logind() {
    let buses = TestBuses::start();
    let _mock = mock_logind(&buses, json!({})).await;
    let fixture = Fixture::start(buses, tempfile::tempdir().unwrap()).await;
    for (name, expected) in [
        ("org.freedesktop.DBus.Error.AccessDenied", "NotAuthorized"),
        (
            "org.freedesktop.DBus.Error.InteractiveAuthorizationRequired",
            "NotAuthorized",
        ),
        ("org.freedesktop.login1.BlockedByInhibitorLock", "Busy"),
        ("org.freedesktop.login1.OperationInProgress", "Busy"),
        (
            "org.freedesktop.login1.SleepVerbNotSupported",
            "NotAvailable",
        ),
        ("org.example.Other", "Failed"),
    ] {
        let code = format!("raise dbus.exceptions.DBusException('x', name='{name}')");
        let method = (MANAGER, "Suspend", "b", "", code.as_str());
        control!(fixture, LOGIND, LOGIND_PATH, MOCK, "AddMethod", &method);
        assert_eq!(
            fixture.perform("suspend").await,
            failure(expected),
            "{name}"
        );
    }
}

#[tokio::test]
async fn reads_and_writes_the_brightness() {
    let buses = TestBuses::start();
    let backlights = tempfile::tempdir().unwrap();
    add_backlight(&backlights, "intel_backlight", "raw", 1000, 500);
    add_backlight(&backlights, "acpi_video0", "firmware", 200, 50);
    let mock = mock_logind(&buses, json!({})).await;
    allow_brightness(&buses.system_client().await, &backlights).await;
    let fixture = Fixture::start(buses, backlights).await;
    assert_eq!(fixture.get("HasBacklight").await, OwnedVariant::from(true));
    assert_eq!(fixture.get("Brightness").await, OwnedVariant::from(0.25));

    let mut changes = fixture.changes().await;
    assert_eq!(fixture.set("Brightness", 0.5).await, Ok(()));
    assert_eq!(fixture.level("acpi_video0"), "100");
    assert_eq!(fixture.level("intel_backlight"), "500\n");
    assert_eq!(fixture.get("Brightness").await, OwnedVariant::from(0.5));
    assert_eq!(changes.next().await, dict! { "Brightness" => 0.5 });
    // 0 becomes the lowest level at which the panel stays on.
    assert_eq!(fixture.set("Brightness", 0.0).await, Ok(()));
    assert_eq!(fixture.level("acpi_video0"), "2");
    assert_eq!(changes.next().await, dict! { "Brightness" => 0.01 });
    for wrong in [-0.5, 1.5, f64::NAN] {
        assert_eq!(
            fixture.set("Brightness", wrong).await,
            failure("InvalidArgument")
        );
    }
    assert_eq!(fixture.level("acpi_video0"), "2");

    // Another program changes it.
    fixture.change_level("acpi_video0", 150);
    fixture.changed.notify_one();
    assert_eq!(changes.next().await, dict! { "Brightness" => 0.75 });
    // Firmware changes it with the power supply and only logind has news.
    fixture.change_level("acpi_video0", 20);
    let sleep = (MANAGER, "PrepareForSleep", "b", vec![Variant::from(false)]);
    control!(fixture, LOGIND, LOGIND_PATH, MOCK, "EmitSignal", &sleep);
    assert_eq!(changes.next().await, dict! { "Brightness" => 0.1 });
    // The device goes, so the next one is used.
    fs::remove_dir_all(fixture.backlights.path().join("acpi_video0")).unwrap();
    fixture.changed.notify_one();
    assert_eq!(changes.next().await, dict! { "Brightness" => 0.5 });

    drop(mock);
    eventually("logind is gone", async || {
        fixture.set("Brightness", 0.9).await == failure("NotAvailable")
    })
    .await;
    assert_eq!(fixture.level("intel_backlight"), "500\n");
}

#[tokio::test]
async fn the_last_brightness_of_many_wins() {
    let buses = TestBuses::start();
    let backlights = tempfile::tempdir().unwrap();
    add_backlight(&backlights, "panel", "raw", 1000, 500);
    let _mock = mock_logind(&buses, json!({})).await;
    allow_brightness(&buses.system_client().await, &backlights).await;
    let fixture = Fixture::start(buses, backlights).await;
    // One connection sends in this order without waiting for the replies.
    let requests = (1..=100).map(|step| fixture.set("Brightness", f64::from(step) / 100.0));
    let results = futures_util::future::join_all(requests).await;
    assert!(results.iter().all(Result::is_ok));
    assert_eq!(fixture.level("panel"), "1000");
    assert_eq!(fixture.get("Brightness").await, OwnedVariant::from(1.0));
}

/// Notes the calls that allow a password prompt. python-dbusmock does not show
/// message flags.
#[derive(Clone, Default)]
struct Prompts(Arc<Mutex<Vec<String>>>);

impl Prompts {
    fn note(&self, header: &Header<'_>) {
        let flags = header.primary().flags();
        if flags.contains(Flags::ALLOW_INTERACTIVE_AUTH) {
            let member = header.member().unwrap().to_string();
            self.0.lock().unwrap().push(member);
        }
    }
}

struct FlagLogind(Prompts);

#[zbus::interface(name = "org.freedesktop.login1.Manager")]
impl FlagLogind {
    fn can_suspend(&self) -> &str {
        "challenge"
    }
    fn can_hibernate(&self) -> &str {
        "challenge"
    }
    fn can_reboot(&self) -> &str {
        "challenge"
    }
    fn can_power_off(&self) -> &str {
        "challenge"
    }
    fn suspend(&self, _interactive: bool, #[zbus(header)] header: Header<'_>) {
        self.0.note(&header);
    }
    fn hibernate(&self, _interactive: bool, #[zbus(header)] header: Header<'_>) {
        self.0.note(&header);
    }
    fn reboot(&self, _interactive: bool, #[zbus(header)] header: Header<'_>) {
        self.0.note(&header);
    }
    fn power_off(&self, _interactive: bool, #[zbus(header)] header: Header<'_>) {
        self.0.note(&header);
    }
}

struct FlagProfiles(Prompts);

#[zbus::interface(name = "org.freedesktop.UPower.PowerProfiles")]
impl FlagProfiles {
    #[zbus(property)]
    fn active_profile(&self) -> &str {
        "balanced"
    }
    #[zbus(property)]
    fn set_active_profile(&self, _profile: String, #[zbus(header)] header: Option<Header<'_>>) {
        self.0.note(&header.unwrap());
    }
    #[zbus(property)]
    fn profiles(&self) -> Vec<Dict> {
        vec![dict! { "Profile" => "balanced" }]
    }
}

#[tokio::test]
async fn lets_the_system_ask_for_a_password() {
    let buses = TestBuses::start();
    let prompts = Prompts::default();
    let services = buses.system_client().await;
    let server = services.object_server();
    server
        .at(LOGIND_PATH, FlagLogind(prompts.clone()))
        .await
        .unwrap();
    server
        .at(PROFILES_PATH, FlagProfiles(prompts.clone()))
        .await
        .unwrap();
    services.request_name(LOGIND).await.unwrap();
    services.request_name(PROFILES).await.unwrap();
    let fixture = Fixture::start(buses, tempfile::tempdir().unwrap()).await;
    fixture.becomes("Profile", "balanced").await;
    for action in ["suspend", "hibernate", "reboot", "power-off"] {
        assert_eq!(fixture.perform(action).await, Ok(()));
    }
    assert_eq!(fixture.set("Profile", "balanced").await, Ok(()));
    let noted = prompts.0.lock().unwrap().clone();
    assert_eq!(noted, ["Suspend", "Hibernate", "Reboot", "PowerOff", "Set"]);
}

/// Starts a real daemon on the private system bus.
async fn daemon(buses: &TestBuses, program: &str, name: &str) -> Process {
    let child = Command::new(program)
        .env("DBUS_SYSTEM_BUS_ADDRESS", buses.system_address())
        .env("POWER_PROFILE_DAEMON_FAKE_DRIVER", "1")
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .spawn()
        .unwrap_or_else(|error| panic!("{program}: {error}"));
    let process = Process(child);
    wait_for_name(&buses.system_client().await, name).await;
    process
}

/// Real programs, with profiles of their own test driver.
#[tokio::test]
async fn works_with_the_real_daemons() {
    let buses = TestBuses::start();
    let polkit = "org.freedesktop.PolicyKit1";
    let _polkit = buses.mock("polkitd", polkit, "{}").await;
    let upower = daemon(&buses, "/usr/libexec/upowerd", UPOWER).await;
    let program = "/usr/libexec/power-profiles-daemon";
    let _profiles = daemon(&buses, program, PROFILES).await;
    let fixture = Fixture::start(buses, tempfile::tempdir().unwrap()).await;
    fixture.becomes("Available", true).await;
    fixture.becomes("Profile", "balanced").await;

    assert_eq!(
        fixture.set("Profile", "performance").await,
        failure("NotAuthorized")
    );
    let path = "/org/freedesktop/PolicyKit1/Authority";
    let switch = vec!["org.freedesktop.UPower.PowerProfiles.switch-profile"];
    control!(fixture, polkit, path, MOCK, "SetAllowed", &switch);
    assert_eq!(fixture.set("Profile", "performance").await, Ok(()));
    fixture.becomes("Profile", "performance").await;

    drop(upower);
    fixture.becomes("Available", false).await;
    let _upower = daemon(&fixture.buses, "/usr/libexec/upowerd", UPOWER).await;
    fixture.becomes("Available", true).await;
}

/// The entry point of the program, with the sysfs and the kernel events of the
/// computer that runs the test.
#[tokio::test]
async fn starts_on_this_computer() {
    let buses = TestBuses::start();
    let context = buses.context().await;
    nexus_power::start(&context).await.unwrap();
    assert_contract(&buses.client().await, SERVICE, PATH, XML).await;
}
