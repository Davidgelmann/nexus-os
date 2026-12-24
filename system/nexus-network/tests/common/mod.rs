//! Helpers of the mock tests.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]
// Each test program uses only some of the helpers.
#![allow(dead_code)]

use std::collections::HashMap;

use futures_util::StreamExt;
use nexus_core::testing::{Process, TestBuses, eventually};
use nexus_core::{Dict, dict};
use zbus::fdo::PropertiesProxy;
use zbus::{Connection, ObjectPath, OwnedVariant, Variant, proxy};

pub const NETWORK_MANAGER: &str = "org.freedesktop.NetworkManager";
pub const MANAGER_PATH: &str = "/org/freedesktop/NetworkManager";
pub const WLAN: &str = "/org/freedesktop/NetworkManager/Devices/wlan0";
pub const PASSWORD: &str = "correct horse battery";

pub const OPEN: u32 = 0;
pub const WPA2: u32 = 0x188;
pub const WPA3: u32 = 0x488;
pub const WPA2_AND_WPA3: u32 = 0x588;
pub const ENTERPRISE: u32 = 0x288;

pub type Settings = HashMap<String, Dict>;

#[proxy(
    interface = "io.github.davidgelmann.Nexus1.Network",
    default_service = "io.github.davidgelmann.Nexus1",
    default_path = "/io/github/davidgelmann/Nexus1/Network"
)]
pub trait Network {
    #[zbus(property(emits_changed_signal = "false"))]
    fn available(&self) -> zbus::Result<bool>;
    #[zbus(property(emits_changed_signal = "false"))]
    fn state(&self) -> zbus::Result<String>;
    #[zbus(property(emits_changed_signal = "false"))]
    fn connectivity(&self) -> zbus::Result<String>;
    #[zbus(property(emits_changed_signal = "false"))]
    fn primary_type(&self) -> zbus::Result<String>;
    #[zbus(property(emits_changed_signal = "false"))]
    fn primary_name(&self) -> zbus::Result<String>;
    #[zbus(property(emits_changed_signal = "false"))]
    fn primary_strength(&self) -> zbus::Result<u8>;
    #[zbus(property(emits_changed_signal = "false"))]
    fn networking_enabled(&self) -> zbus::Result<bool>;
    #[zbus(property)]
    fn set_networking_enabled(&self, enabled: bool) -> zbus::Result<()>;
    #[zbus(property(emits_changed_signal = "false"))]
    fn wifi_available(&self) -> zbus::Result<bool>;
    #[zbus(property(emits_changed_signal = "false"))]
    fn wifi_enabled(&self) -> zbus::Result<bool>;
    #[zbus(property)]
    fn set_wifi_enabled(&self, enabled: bool) -> zbus::Result<()>;
    #[zbus(property(emits_changed_signal = "false"))]
    fn access_points(&self) -> zbus::Result<Vec<Dict>>;
    #[zbus(property(emits_changed_signal = "false"))]
    fn connections(&self) -> zbus::Result<Vec<Dict>>;
    #[zbus(property(emits_changed_signal = "false"))]
    fn devices(&self) -> zbus::Result<Vec<Dict>>;
    fn scan_wifi(&self) -> zbus::Result<()>;
    fn connect_wifi(&self, ssid: &str, password: &str, hidden: bool) -> zbus::Result<()>;
    fn activate_connection(&self, uuid: &str) -> zbus::Result<()>;
    fn deactivate_connection(&self, uuid: &str) -> zbus::Result<()>;
    fn forget_connection(&self, uuid: &str) -> zbus::Result<()>;
    fn set_autoconnect(&self, uuid: &str, enabled: bool) -> zbus::Result<()>;
}

/// The service, a client of it and a mock of NetworkManager with one adapter.
pub struct Setup {
    pub buses: TestBuses,
    pub network: NetworkProxy<'static>,
    /// Controls the mock.
    pub system: Connection,
    pub mock: Option<Process>,
    _context: nexus_core::Context,
}

impl Setup {
    pub async fn new(parameters: &str) -> Self {
        let buses = TestBuses::start();
        let system = buses.system_client().await;
        let mock = start_mock(&buses, parameters).await;
        call(
            &system,
            MANAGER_PATH,
            "org.freedesktop.DBus.Mock",
            "AddWiFiDevice",
            &("wlan0", "wlan0", 30i32),
        )
        .await;
        let context = buses.context().await;
        nexus_network::start(&context).await.unwrap();
        let network = NetworkProxy::new(&buses.client().await).await.unwrap();
        eventually("the adapter shows up", async || {
            network.wifi_available().await.unwrap()
        })
        .await;
        Self {
            buses,
            network,
            system,
            mock: Some(mock),
            _context: context,
        }
    }

    /// Calls a method of the mock.
    pub async fn call<B>(
        &self,
        path: &str,
        interface: &str,
        method: &str,
        body: &B,
    ) -> zbus::Message
    where
        B: serde::Serialize + zbus::Type,
    {
        call(&self.system, path, interface, method, body).await
    }

    pub async fn add_access_point(&self, name: &str, ssid: &str, strength: u8, security: u32) {
        let address = "00:11:22:33:44:55";
        let body = (
            WLAN, name, ssid, address, 2u32, 2412u32, 54000u32, strength, security,
        );
        self.call(WLAN, "org.freedesktop.DBus.Mock", "AddAccessPoint", &body)
            .await;
        let shown = String::from(ssid);
        eventually("the network shows up", async || {
            self.access_point(&shown).await.is_some()
        })
        .await;
    }

    pub async fn change(&self, path: &str, interface: &str, properties: Dict) {
        self.call(
            path,
            "org.freedesktop.DBus.Mock",
            "UpdateProperties",
            &(interface, properties),
        )
        .await;
    }

    pub async fn access_point(&self, ssid: &str) -> Option<Dict> {
        let networks = self.network.access_points().await.unwrap();
        networks
            .into_iter()
            .find(|network| text(network, "ssid") == ssid)
    }

    /// Saves a Wi-Fi profile the way another program would.
    pub async fn save(&self, uuid: &str, ssid: &str, password: &str) {
        let mut settings = Settings::from([
            (
                "connection".to_owned(),
                dict! { "id" => ssid, "uuid" => uuid, "type" => "802-11-wireless" },
            ),
            (
                "802-11-wireless".to_owned(),
                dict! { "ssid" => ssid.as_bytes().to_vec() },
            ),
        ]);
        if !password.is_empty() {
            settings.insert(
                "802-11-wireless-security".to_owned(),
                dict! { "key-mgmt" => "wpa-psk", "psk" => password },
            );
        }
        self.call(
            "/org/freedesktop/NetworkManager/Settings",
            "org.freedesktop.NetworkManager.Settings",
            "AddConnection",
            &(settings,),
        )
        .await;
        eventually("the profile shows up", async || {
            self.connection(uuid).await.is_some()
        })
        .await;
    }

    pub async fn connection(&self, uuid: &str) -> Option<Dict> {
        let connections = self.network.connections().await.unwrap();
        connections
            .into_iter()
            .find(|connection| text(connection, "uuid") == uuid)
    }

    /// How often a method of this object was called.
    pub async fn count(&self, path: &str, method: &str) -> usize {
        let mock = "org.freedesktop.DBus.Mock";
        let reply = self.call(path, mock, "GetMethodCalls", &(method,)).await;
        let calls: Vec<(u64, Vec<OwnedVariant>)> = reply.body().deserialize().unwrap();
        calls.len()
    }

    /// Everything that the mock has saved, passwords included.
    pub async fn saved(&self) -> Vec<Settings> {
        let settings = "org.freedesktop.NetworkManager.Settings";
        let path = "/org/freedesktop/NetworkManager/Settings";
        let reply = self.call(path, settings, "ListConnections", &()).await;
        let body = reply.body();
        let mut saved = Vec::new();
        for path in body.deserialize::<Vec<ObjectPath<'_>>>().unwrap() {
            let interface = "org.freedesktop.NetworkManager.Settings.Connection";
            let reply = self.call(&path, interface, "GetSettings", &()).await;
            saved.push(reply.body().deserialize().unwrap());
        }
        saved
    }

    /// Counts `PropertiesChanged` signals with this property until `last`
    /// appears in one of them.
    pub async fn count_changes(
        &self,
        property: &str,
        trigger: impl Future<Output = ()>,
        last: impl Fn(&OwnedVariant) -> bool,
    ) -> usize {
        let client = self.buses.client().await;
        let properties = PropertiesProxy::builder(&client)
            .destination("io.github.davidgelmann.Nexus1")
            .path("/io/github/davidgelmann/Nexus1/Network")
            .build()
            .await
            .unwrap();
        let mut signals = properties.receive_properties_changed().await.unwrap();
        trigger.await;
        let mut count = 0;
        let search = async {
            while let Some(signal) = signals.next().await {
                let arguments = signal.args().unwrap();
                if let Some(value) = arguments.changed_properties().get(property) {
                    count += 1;
                    if last(&value.try_to_owned().unwrap()) {
                        return;
                    }
                }
            }
        };
        tokio::time::timeout(std::time::Duration::from_secs(10), search)
            .await
            .unwrap();
        count
    }
}

pub async fn start_mock(buses: &TestBuses, parameters: &str) -> Process {
    let template = concat!(
        env!("CARGO_MANIFEST_DIR"),
        "/tests/common/networkmanager.py"
    );
    let process = buses.mock(template, NETWORK_MANAGER, parameters).await;
    let system = buses.system_client().await;
    // The mock takes its name before the template is ready.
    eventually("the mock is ready", async || {
        system
            .call_method(
                Some(NETWORK_MANAGER),
                "/org/freedesktop/NetworkManager/Settings",
                Some("org.freedesktop.NetworkManager.Settings"),
                "ListConnections",
                &(),
            )
            .await
            .is_ok()
    })
    .await;
    process
}

async fn call<B>(
    system: &Connection,
    path: &str,
    interface: &str,
    method: &str,
    body: &B,
) -> zbus::Message
where
    B: serde::Serialize + zbus::Type,
{
    system
        .call_method(Some(NETWORK_MANAGER), path, Some(interface), method, body)
        .await
        .unwrap()
}

pub fn text(dict: &Dict, key: &str) -> String {
    dict[key].clone().try_into().unwrap()
}

pub fn flag(dict: &Dict, key: &str) -> bool {
    bool::try_from(&dict[key]).unwrap()
}

pub fn strength(dict: &Dict) -> u8 {
    u8::try_from(&dict["strength"]).unwrap()
}

/// Checks the name of a NEXUS error and returns its text.
#[track_caller]
pub fn assert_error<T: std::fmt::Debug>(result: zbus::Result<T>, name: &str) -> String {
    match result {
        Err(zbus::Error::MethodError(actual, text, _)) => {
            let expected = format!("io.github.davidgelmann.Nexus1.Error.{name}");
            assert_eq!(actual.as_str(), expected, "{text:?}");
            text.unwrap_or_default()
        }
        other => panic!("expected {name}, got {other:?}"),
    }
}

/// `value` as the mock wants it in a dictionary.
pub fn path(path: &str) -> Variant<'static> {
    Variant::from(ObjectPath::try_from(path.to_owned()).unwrap())
}
