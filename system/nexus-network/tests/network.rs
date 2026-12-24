//! The service against a mock of NetworkManager.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

mod common;

use common::*;
use nexus_core::dict;
use nexus_core::testing::{TestBuses, assert_contract, eventually};

const CONTRACT: &str = include_str!("../../interfaces/io.github.davidgelmann.Nexus1.Network.xml");
const UUID: &str = "11111111-2222-3333-4444-555555555555";
const ACCESS_POINT: &str = "org.freedesktop.NetworkManager.AccessPoint";

fn passwords() -> String {
    format!(r#"{{"Passwords": {{"Home": "{PASSWORD}"}}}}"#)
}

#[tokio::test]
async fn without_networkmanager() {
    let buses = TestBuses::start();
    let context = buses.context().await;
    nexus_network::start(&context).await.unwrap();
    let client = buses.client().await;
    let path = "/io/github/davidgelmann/Nexus1/Network";
    assert_contract(&client, "io.github.davidgelmann.Nexus1", path, CONTRACT).await;

    let network = NetworkProxy::new(&client).await.unwrap();
    assert!(!network.available().await.unwrap());
    assert_eq!(network.state().await.unwrap(), "unknown");
    assert!(network.access_points().await.unwrap().is_empty());
    assert_error(network.scan_wifi().await, "NotAvailable");
    assert_error(
        network.connect_wifi("Home", "", false).await,
        "NotAvailable",
    );
    assert_error(network.activate_connection(UUID).await, "NotAvailable");
    assert_error(network.deactivate_connection(UUID).await, "NotAvailable");
    assert_error(network.forget_connection(UUID).await, "NotAvailable");
    assert_error(network.set_autoconnect(UUID, true).await, "NotAvailable");
    assert_error(network.set_wifi_enabled(true).await, "NotAvailable");
    assert_error(network.set_networking_enabled(true).await, "NotAvailable");
}

#[tokio::test]
async fn comes_back_after_a_restart() {
    let mut setup = Setup::new("{}").await;
    setup.add_access_point("ap1", "Home", 70, WPA2).await;
    assert!(setup.network.available().await.unwrap());
    assert_eq!(setup.network.state().await.unwrap(), "connected");
    assert_eq!(setup.network.connectivity().await.unwrap(), "full");

    setup.mock = None;
    eventually("the service notices the end", async || {
        !setup.network.available().await.unwrap()
    })
    .await;
    assert!(setup.network.access_points().await.unwrap().is_empty());
    assert!(!setup.network.wifi_available().await.unwrap());

    setup.mock = Some(start_mock(&setup.buses, "{}").await);
    eventually("the service notices the return", async || {
        setup.network.available().await.unwrap()
    })
    .await;
    let body = ("eth0", "eth0", 100i32);
    setup
        .call(
            MANAGER_PATH,
            "org.freedesktop.DBus.Mock",
            "AddEthernetDevice",
            &body,
        )
        .await;
    eventually("the new device shows up", async || {
        let devices = setup.network.devices().await.unwrap();
        devices.len() == 1
            && text(&devices[0], "name") == "eth0"
            && text(&devices[0], "type") == "ethernet"
            && text(&devices[0], "state") == "connected"
            && text(&devices[0], "hardwareAddress") == "78:DD:08:D2:3D:43"
    })
    .await;
}

#[tokio::test]
async fn lists_networks_strongest_first() {
    let setup = Setup::new("{}").await;
    setup.add_access_point("ap1", "Home", 40, WPA2).await;
    setup
        .add_access_point("ap2", "Office", 60, ENTERPRISE)
        .await;
    setup.add_access_point("ap3", "Home", 80, WPA2).await;
    setup.add_access_point("ap4", "Cafe", 20, OPEN).await;
    let mut shown = Vec::new();
    for network in setup.network.access_points().await.unwrap() {
        shown.push((
            text(&network, "ssid"),
            strength(&network),
            text(&network, "security"),
        ));
    }
    let expected = [
        ("Home", 80, "wpa"),
        ("Office", 60, "enterprise"),
        ("Cafe", 20, "none"),
    ];
    let expected =
        expected.map(|(ssid, strength, security)| (ssid.to_owned(), strength, security.to_owned()));
    assert_eq!(shown, expected);
    setup.network.scan_wifi().await.unwrap();
}

#[tokio::test]
async fn joins_a_new_network() {
    let setup = Setup::new(&passwords()).await;
    setup.add_access_point("ap1", "Home", 70, WPA2).await;
    setup
        .network
        .connect_wifi("Home", PASSWORD, false)
        .await
        .unwrap();
    eventually("the network is active", async || {
        let network = setup.access_point("Home").await.unwrap();
        flag(&network, "active") && flag(&network, "saved")
    })
    .await;
    assert_eq!(setup.network.primary_type().await.unwrap(), "wifi");
    assert_eq!(setup.network.primary_name().await.unwrap(), "Home");
    assert_eq!(setup.network.primary_strength().await.unwrap(), 70);
    let saved = setup.saved().await;
    assert_eq!(saved.len(), 1);
    let security = &saved[0]["802-11-wireless-security"];
    assert_eq!(text(security, "key-mgmt"), "wpa-psk");
    assert_eq!(text(security, "psk"), PASSWORD);

    // Already there: nothing to do, and no second profile.
    setup.network.connect_wifi("Home", "", false).await.unwrap();
    assert_eq!(setup.saved().await.len(), 1);
}

async fn wrong_password(parameters: &str) {
    let setup = Setup::new(parameters).await;
    setup.add_access_point("ap1", "Home", 70, WPA2).await;
    let result = setup.network.connect_wifi("Home", "wrong password", false);
    let message = assert_error(result.await, "InvalidArgument");
    assert!(message.contains("password is wrong"), "{message}");
    assert!(setup.saved().await.is_empty());
    eventually("the network is not saved", async || {
        let network = setup.access_point("Home").await.unwrap();
        !flag(&network, "saved") && !flag(&network, "active")
    })
    .await;
    // The next attempt is not disturbed by the first one.
    setup
        .network
        .connect_wifi("Home", PASSWORD, false)
        .await
        .unwrap();
}

#[tokio::test]
async fn a_wrong_password_is_not_saved() {
    wrong_password(&passwords()).await;
}

#[tokio::test]
async fn a_wrong_password_is_not_saved_when_the_answer_is_late() {
    wrong_password(&passwords().replacen('{', r#"{"Slow": true, "#, 1)).await;
}

#[tokio::test]
async fn reuses_a_saved_profile() {
    let setup = Setup::new(&passwords()).await;
    setup.add_access_point("ap1", "Home", 70, WPA2).await;
    setup.save(UUID, "Home", "old password").await;
    assert_error(
        setup.network.connect_wifi("Home", "", false).await,
        "InvalidArgument",
    );
    // A profile that existed before stays, even if its password is wrong.
    assert_eq!(setup.saved().await.len(), 1);
    setup
        .network
        .connect_wifi("Home", PASSWORD, false)
        .await
        .unwrap();
    let saved = setup.saved().await;
    assert_eq!(saved.len(), 1);
    assert_eq!(text(&saved[0]["connection"], "uuid"), UUID);
    assert_eq!(text(&saved[0]["802-11-wireless-security"], "psk"), PASSWORD);

    setup.network.deactivate_connection(UUID).await.unwrap();
    setup.network.connect_wifi("Home", "", false).await.unwrap();
}

#[tokio::test]
async fn searches_for_a_saved_network_that_hides_its_name() {
    let setup = Setup::new("{}").await;
    setup.save(UUID, "Secret", PASSWORD).await;
    setup
        .network
        .connect_wifi("Secret", "", true)
        .await
        .unwrap();
    let saved = setup.saved().await;
    assert_eq!(saved.len(), 1);
    assert!(flag(&saved[0]["802-11-wireless"], "hidden"));
    assert_eq!(text(&saved[0]["802-11-wireless-security"], "psk"), PASSWORD);
}

#[tokio::test]
async fn picks_the_key_management() {
    let setup = Setup::new("{}").await;
    setup.add_access_point("ap1", "New", 70, WPA3).await;
    setup.add_access_point("ap2", "Cafe", 70, OPEN).await;
    let network = &setup.network;
    network.connect_wifi("New", "short", false).await.unwrap();
    network.connect_wifi("Cafe", "", false).await.unwrap();
    network
        .connect_wifi("Secret", "12345678", true)
        .await
        .unwrap();
    for settings in setup.saved().await {
        let security = settings.get("802-11-wireless-security");
        let hidden = settings["802-11-wireless"].contains_key("hidden");
        let key_management = security.map(|section| text(section, "key-mgmt"));
        match text(&settings["connection"], "id").as_str() {
            "New" => assert_eq!((key_management.as_deref(), hidden), (Some("sae"), false)),
            "Cafe" => assert_eq!((key_management.as_deref(), hidden), (None, false)),
            "Secret" => assert_eq!((key_management.as_deref(), hidden), (Some("wpa-psk"), true)),
            other => panic!("unexpected profile {other}"),
        }
    }
    assert_eq!(setup.saved().await.len(), 3);
}

#[tokio::test]
async fn refuses_what_cannot_work() {
    let setup = Setup::new("{}").await;
    setup.add_access_point("ap1", "Home", 70, WPA2).await;
    setup.add_access_point("ap2", "Cafe", 60, OPEN).await;
    setup
        .add_access_point("ap3", "Office", 50, ENTERPRISE)
        .await;
    let long = "x".repeat(33);
    for (ssid, password, hidden, error) in [
        ("", "", false, "InvalidArgument"),
        ("Home", "", false, "InvalidArgument"),
        ("Home", "1234567", false, "InvalidArgument"),
        ("Cafe", "12345678", false, "InvalidArgument"),
        ("Office", "12345678", false, "Failed"),
        ("Away", "12345678", false, "NotFound"),
        ("Away", "1234567", true, "InvalidArgument"),
        (long.as_str(), "", true, "InvalidArgument"),
    ] {
        let result = setup.network.connect_wifi(ssid, password, hidden).await;
        assert_error(result, error);
    }
    assert!(setup.saved().await.is_empty());
    for uuid in ["", "no uuid", "../../etc"] {
        assert_error(
            setup.network.activate_connection(uuid).await,
            "InvalidArgument",
        );
    }
    assert_error(setup.network.activate_connection(UUID).await, "NotFound");
    assert_error(setup.network.deactivate_connection(UUID).await, "NotFound");
    assert_error(setup.network.forget_connection(UUID).await, "NotFound");
    assert_error(setup.network.set_autoconnect(UUID, true).await, "NotFound");
}

#[tokio::test]
async fn joins_a_network_whose_name_is_not_text() {
    let setup = Setup::new("{}").await;
    setup.add_access_point("ap1", "Cafe", 70, OPEN).await;
    let radio = "/org/freedesktop/NetworkManager/AccessPoint/ap1";
    let name = b"caf\xe9".to_vec();
    setup
        .change(radio, ACCESS_POINT, dict! { "Ssid" => name.clone() })
        .await;
    let shown = "caf\u{fffd}";
    eventually("the network has the new name", async || {
        setup.access_point(shown).await.is_some()
    })
    .await;
    setup.network.connect_wifi(shown, "", false).await.unwrap();
    let saved = setup.saved().await;
    let ssid = saved[0]["802-11-wireless"]["ssid"].clone();
    assert_eq!(Vec::<u8>::try_from(ssid).unwrap(), name);
}

#[tokio::test]
async fn manages_saved_connections() {
    let setup = Setup::new("{}").await;
    setup.add_access_point("ap1", "Home", 70, WPA2).await;
    setup.save(UUID, "Home", PASSWORD).await;
    let network = &setup.network;
    let connection = setup.connection(UUID).await.unwrap();
    assert_eq!(text(&connection, "name"), "Home");
    assert_eq!(text(&connection, "type"), "wifi");
    assert!(flag(&connection, "autoconnect"));
    assert!(!flag(&connection, "active"));

    network.set_autoconnect(UUID, false).await.unwrap();
    eventually("autoconnect is off", async || {
        !flag(&setup.connection(UUID).await.unwrap(), "autoconnect")
    })
    .await;

    network.activate_connection(UUID).await.unwrap();
    eventually("the connection is active", async || {
        let connection = setup.connection(UUID).await.unwrap();
        flag(&connection, "active") && text(&connection, "device") == "wlan0"
    })
    .await;

    network.deactivate_connection(UUID).await.unwrap();
    eventually("the connection is not active", async || {
        !flag(&setup.connection(UUID).await.unwrap(), "active")
    })
    .await;

    network.forget_connection(UUID).await.unwrap();
    eventually("the connection is gone", async || {
        setup.connection(UUID).await.is_none()
    })
    .await;
    assert!(setup.saved().await.is_empty());
}

#[tokio::test]
async fn switches() {
    let setup = Setup::new("{}").await;
    let network = &setup.network;
    assert!(network.wifi_enabled().await.unwrap());
    network.set_wifi_enabled(false).await.unwrap();
    assert!(!network.wifi_enabled().await.unwrap());
    assert_error(network.scan_wifi().await, "NotAvailable");
    assert_error(network.connect_wifi("Home", "", true).await, "NotAvailable");

    let blocked = dict! { "WirelessHardwareEnabled" => false };
    setup.change(MANAGER_PATH, NETWORK_MANAGER, blocked).await;
    assert_error(network.set_wifi_enabled(true).await, "NotAvailable");

    network.set_networking_enabled(false).await.unwrap();
    assert!(!network.networking_enabled().await.unwrap());
    eventually("networking sleeps", async || {
        network.state().await.unwrap() == "asleep"
    })
    .await;
    network.set_networking_enabled(true).await.unwrap();
    assert!(network.networking_enabled().await.unwrap());
}

#[tokio::test]
async fn strength_changes_are_coalesced() {
    let setup = Setup::new("{}").await;
    setup.add_access_point("ap1", "Home", 50, WPA2).await;
    let radio = "/org/freedesktop/NetworkManager/AccessPoint/ap1";
    let changes = async {
        for step in 0..100u8 {
            let properties = dict! { "Strength" => 1 + step % 90 };
            setup.change(radio, ACCESS_POINT, properties).await;
        }
        setup
            .change(radio, ACCESS_POINT, dict! { "Strength" => 99u8 })
            .await;
    };
    let last = |value: &zbus::OwnedVariant| {
        let networks: Vec<nexus_core::Dict> = value.clone().try_into().unwrap();
        strength(&networks[0]) == 99
    };
    let count = setup.count_changes("AccessPoints", changes, last).await;
    assert!(count <= 5, "{count} signals for 101 changes");
}

#[tokio::test]
async fn the_primary_connection_follows() {
    let setup = Setup::new("{}").await;
    setup.add_access_point("ap1", "Home", 50, OPEN).await;
    setup.network.connect_wifi("Home", "", false).await.unwrap();
    eventually("Wi-Fi is primary", async || {
        setup.network.primary_type().await.unwrap() == "wifi"
    })
    .await;
    let none = (NETWORK_MANAGER, "PrimaryConnection", path("/"));
    setup
        .call(
            MANAGER_PATH,
            "org.freedesktop.DBus.Properties",
            "Set",
            &none,
        )
        .await;
    eventually("nothing is primary", async || {
        setup.network.primary_type().await.unwrap().is_empty()
            && setup.network.primary_strength().await.unwrap() == 0
    })
    .await;
}
