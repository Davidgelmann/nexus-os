//! The service against the real NetworkManager, in namespaces of its own. This
//! needs root and the right to make namespaces, so it only runs on request:
//! see the README.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

mod common;
#[path = "common/real.rs"]
mod real;

use common::{NETWORK_MANAGER, NetworkProxy, Settings, assert_error, flag, text};
use nexus_core::testing::{TestBuses, assert_contract, eventually};
use nexus_core::{Dict, dict};
use real::RealNetworkManager;
use zbus::{Connection, OwnedObjectPath};

const CONTRACT: &str = include_str!("../../interfaces/io.github.davidgelmann.Nexus1.Network.xml");
const FIXED: &str = "11111111-2222-3333-4444-000000000001";
const AUTOMATIC: &str = "11111111-2222-3333-4444-000000000002";
const WIFI: &str = "11111111-2222-3333-4444-000000000003";

async fn save(system: &Connection, settings: Settings) -> OwnedObjectPath {
    system
        .call_method(
            Some(NETWORK_MANAGER),
            "/org/freedesktop/NetworkManager/Settings",
            Some("org.freedesktop.NetworkManager.Settings"),
            "AddConnection",
            &(settings,),
        )
        .await
        .unwrap()
        .body()
        .deserialize()
        .unwrap()
}

fn wired(uuid: &str, name: &str, ip4: Dict) -> Settings {
    let connection = dict! {
        "id" => name,
        "uuid" => uuid,
        "type" => "802-3-ethernet",
        "interface-name" => "nexus0",
        "autoconnect" => false,
    };
    Settings::from([
        ("connection".to_owned(), connection),
        ("ipv4".to_owned(), ip4),
        ("ipv6".to_owned(), dict! { "method" => "disabled" }),
    ])
}

async fn connection(network: &NetworkProxy<'_>, uuid: &str) -> Option<Dict> {
    let connections = network.connections().await.unwrap();
    connections
        .into_iter()
        .find(|connection| text(connection, "uuid") == uuid)
}

async fn device(network: &NetworkProxy<'_>, name: &str) -> Option<Dict> {
    let devices = network.devices().await.unwrap();
    devices
        .into_iter()
        .find(|device| text(device, "name") == name)
}

#[tokio::test]
#[ignore = "needs root and namespaces, see the README"]
async fn wired_connections() {
    let buses = TestBuses::start();
    let mut manager = RealNetworkManager::start(&buses).await;
    // Both ends stay in the namespace, so nothing leaves it.
    manager.run(&[
        "ip", "link", "add", "nexus0", "type", "veth", "peer", "name", "nexus1",
    ]);
    manager.run(&["ip", "link", "set", "nexus1", "up"]);

    let context = buses.context().await;
    nexus_network::start(&context).await.unwrap();
    let client = buses.client().await;
    let path = "/io/github/davidgelmann/Nexus1/Network";
    assert_contract(&client, "io.github.davidgelmann.Nexus1", path, CONTRACT).await;
    let network = NetworkProxy::new(&client).await.unwrap();
    assert!(network.available().await.unwrap());
    assert!(network.networking_enabled().await.unwrap());
    assert!(!network.wifi_available().await.unwrap());
    assert_error(
        network.connect_wifi("Home", "", false).await,
        "NotAvailable",
    );
    eventually("the link shows up", async || {
        device(&network, "nexus0")
            .await
            .is_some_and(|device| text(&device, "state") == "disconnected")
    })
    .await;
    assert!(device(&network, "lo").await.is_none());

    let system = buses.system_client().await;
    let address = dict! { "address" => "198.51.100.10", "prefix" => 24u32 };
    let fixed = dict! {
        "method" => "manual",
        "address-data" => vec![address],
        "gateway" => "198.51.100.1",
    };
    save(&system, wired(FIXED, "Fixed", fixed)).await;
    // No DHCP server exists, so this one has to fail.
    let automatic = dict! { "method" => "auto", "dhcp-timeout" => 2i32, "may-fail" => false };
    save(&system, wired(AUTOMATIC, "Automatic", automatic)).await;
    eventually("the profiles show up", async || {
        network.connections().await.unwrap().len() == 2
    })
    .await;

    network.activate_connection(FIXED).await.unwrap();
    eventually("the connection is primary", async || {
        network.primary_type().await.unwrap() == "ethernet"
            && network.primary_name().await.unwrap() == "Fixed"
            && network.state().await.unwrap() == "connected"
    })
    .await;
    let active = connection(&network, FIXED).await.unwrap();
    assert!(flag(&active, "active"));
    assert_eq!(text(&active, "device"), "nexus0");
    let link = device(&network, "nexus0").await.unwrap();
    assert_eq!(text(&link, "type"), "ethernet");
    assert_eq!(text(&link, "state"), "connected");
    assert_eq!(text(&link, "hardwareAddress").len(), 17);
    eventually("the address shows up", async || {
        let link = device(&network, "nexus0").await.unwrap();
        Vec::<String>::try_from(link["addresses"].clone()).unwrap() == ["198.51.100.10"]
    })
    .await;

    // The device has to leave the first connection for this one, which must
    // not count as the reason of the failure.
    let message = assert_error(network.activate_connection(AUTOMATIC).await, "Failed");
    assert_eq!(message, "the network gave no address", "{}", manager.log());

    network.activate_connection(FIXED).await.unwrap();
    network.deactivate_connection(FIXED).await.unwrap();
    eventually("the connection is down", async || {
        !flag(&connection(&network, FIXED).await.unwrap(), "active")
            && network.primary_type().await.unwrap().is_empty()
    })
    .await;

    network.set_autoconnect(FIXED, true).await.unwrap();
    eventually("autoconnect is on", async || {
        flag(&connection(&network, FIXED).await.unwrap(), "autoconnect")
    })
    .await;
    network.forget_connection(FIXED).await.unwrap();
    eventually("the profile is gone", async || {
        connection(&network, FIXED).await.is_none()
    })
    .await;
    assert_error(network.activate_connection(FIXED).await, "NotFound");

    network.set_networking_enabled(false).await.unwrap();
    assert!(!network.networking_enabled().await.unwrap());
    assert_eq!(network.state().await.unwrap(), "asleep");
    network.set_networking_enabled(true).await.unwrap();

    manager.stop_daemon();
    eventually("the service notices the end", async || {
        !network.available().await.unwrap()
    })
    .await;
    assert!(network.devices().await.unwrap().is_empty());
    manager.start_daemon(&buses).await;
    eventually("the service notices the return", async || {
        network.available().await.unwrap() && device(&network, "nexus0").await.is_some()
    })
    .await;
}

#[tokio::test]
#[ignore = "needs root and namespaces, see the README"]
async fn autoconnect_keeps_the_password() {
    let buses = TestBuses::start();
    let _manager = RealNetworkManager::start(&buses).await;
    let system = buses.system_client().await;
    let settings = Settings::from([
        (
            "connection".to_owned(),
            dict! { "id" => "Home", "uuid" => WIFI, "type" => "802-11-wireless" },
        ),
        (
            "802-11-wireless".to_owned(),
            dict! { "ssid" => b"Home".to_vec() },
        ),
        (
            "802-11-wireless-security".to_owned(),
            dict! { "key-mgmt" => "wpa-psk", "psk" => "correct horse" },
        ),
    ]);
    let path = save(&system, settings).await;
    let context = buses.context().await;
    nexus_network::start(&context).await.unwrap();
    let network = NetworkProxy::new(&buses.client().await).await.unwrap();
    let saved = connection(&network, WIFI).await.unwrap();
    assert_eq!(text(&saved, "type"), "wifi");
    assert!(flag(&saved, "autoconnect"));
    network.set_autoconnect(WIFI, false).await.unwrap();
    eventually("autoconnect is off", async || {
        !flag(&connection(&network, WIFI).await.unwrap(), "autoconnect")
    })
    .await;
    let secrets: Settings = system
        .call_method(
            Some(NETWORK_MANAGER),
            &path,
            Some("org.freedesktop.NetworkManager.Settings.Connection"),
            "GetSecrets",
            &("802-11-wireless-security",),
        )
        .await
        .unwrap()
        .body()
        .deserialize()
        .unwrap();
    let security = &secrets["802-11-wireless-security"];
    assert_eq!(text(security, "psk"), "correct horse");
}
