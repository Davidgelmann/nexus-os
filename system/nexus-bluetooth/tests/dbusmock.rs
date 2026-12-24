//! The service against python-dbusmock's BlueZ.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

mod common;

use std::collections::HashMap;
use std::time::Duration;

use common::{Client, PATH, PHONE, XML, assert_error, start, timing};
use nexus_bluetooth::Timing;
use nexus_core::bus::SERVICE;
use nexus_core::testing::{Process, TestBuses, assert_contract, eventually};
use zbus::Connection;

const MOCK: &str = "org.bluez.Mock";

struct Bluez {
    connection: Connection,
    process: Option<Process>,
}

impl Bluez {
    async fn start(buses: &TestBuses) -> Self {
        Self {
            connection: buses.system_client().await,
            process: Some(buses.mock("bluez5", "org.bluez", "{}").await),
        }
    }

    async fn with_phone(buses: &TestBuses) -> Self {
        let bluez = Self::start(buses).await;
        bluez.call("AddAdapter", &("hci0", "laptop")).await;
        // The template cannot search before it has a filter, unlike BlueZ.
        bluez
            .connection
            .call_method(
                Some("org.bluez"),
                "/org/bluez/hci0",
                Some("org.bluez.Adapter1"),
                "SetDiscoveryFilter",
                &(HashMap::<String, zbus::OwnedVariant>::new(),),
            )
            .await
            .unwrap();
        bluez.call("AddDevice", &("hci0", PHONE, "My Phone")).await;
        bluez
    }

    async fn call<B: serde::Serialize + zbus::Type>(&self, method: &str, body: &B) {
        self.connection
            .call_method(Some("org.bluez"), "/", Some(MOCK), method, body)
            .await
            .unwrap();
    }

    /// How often a method of an object was called.
    async fn count(&self, path: &str, method: &str) -> usize {
        let calls: Vec<(u64, Vec<zbus::OwnedVariant>)> = self
            .connection
            .call_method(
                Some("org.bluez"),
                path,
                Some("org.freedesktop.DBus.Mock"),
                "GetMethodCalls",
                &(method,),
            )
            .await
            .unwrap()
            .body()
            .deserialize()
            .unwrap();
        calls.len()
    }

    fn stop(&mut self) {
        self.process = None;
    }
}

#[tokio::test]
async fn offers_the_contract_without_bluez() {
    let buses = TestBuses::start();
    let (_context, client) = start(&buses, timing()).await;
    assert_contract(&client.connection, SERVICE, PATH, XML).await;
    let proxy = &client.proxy;
    assert!(!proxy.available().await.unwrap());
    assert!(!proxy.enabled().await.unwrap());
    assert!(proxy.devices().await.unwrap().is_empty());
    assert_error(proxy.start_discovery().await, "NotAvailable");
    assert_error(proxy.set_enabled(true).await, "NotAvailable");
    assert_error(proxy.set_discoverable(true).await, "NotAvailable");
    assert_error(proxy.pair(PHONE).await, "NotAvailable");
    assert_error(proxy.connect("nonsense").await, "InvalidArgument");
    proxy.stop_discovery().await.unwrap();
}

#[tokio::test]
async fn follows_adapters_and_devices() {
    let buses = TestBuses::start();
    let bluez = Bluez::start(&buses).await;
    let (_context, client) = start(&buses, timing()).await;
    assert!(!client.proxy.available().await.unwrap());

    bluez.call("AddAdapter", &("hci0", "laptop")).await;
    client.available(true).await;
    assert!(client.proxy.enabled().await.unwrap());
    bluez.call("AddDevice", &("hci0", PHONE, "My Phone")).await;
    client.phone_has("name", "My Phone").await;
    let phone = client.phone().await.unwrap();
    let expected = nexus_core::dict! {
        "address" => PHONE,
        "name" => "My Phone",
        "icon" => "phone",
        "paired" => false,
        "trusted" => false,
        "connected" => false,
        "battery" => -1i32,
        "rssi" => -79i16,
    };
    assert_eq!(phone, expected);

    bluez.call("RemoveAdapter", &("hci0",)).await;
    client.available(false).await;
    assert!(client.proxy.devices().await.unwrap().is_empty());
}

#[tokio::test]
async fn pairs_connects_and_removes() {
    let buses = TestBuses::start();
    let _bluez = Bluez::with_phone(&buses).await;
    let (_context, client) = start(&buses, timing()).await;
    client.phone_has("paired", false).await;
    let proxy = &client.proxy;

    // Lower case is the same address.
    proxy.pair(&PHONE.to_lowercase()).await.unwrap();
    client.phone_has("paired", true).await;
    client.phone_has("trusted", true).await;
    // The person gets what they want, so these are no errors.
    proxy.pair(PHONE).await.unwrap();
    proxy.connect(PHONE).await.unwrap();
    client.phone_has("connected", true).await;
    proxy.connect(PHONE).await.unwrap();
    proxy.disconnect(PHONE).await.unwrap();
    client.phone_has("connected", false).await;
    proxy.disconnect(PHONE).await.unwrap();

    proxy.remove(PHONE).await.unwrap();
    eventually("the phone is gone", async || client.phone().await.is_none()).await;
    assert_error(proxy.remove(PHONE).await, "NotFound");
    assert_error(proxy.pair(PHONE).await, "NotFound");
    assert_error(proxy.answer_pairing(PHONE, true, "").await, "NotFound");
}

#[tokio::test]
async fn switches_bluetooth_and_visibility() {
    let buses = TestBuses::start();
    let bluez = Bluez::with_phone(&buses).await;
    bluez.call("AddAdapter", &("hci1", "dongle")).await;
    let (_context, client) = start(&buses, timing()).await;
    client.available(true).await;
    let proxy = &client.proxy;

    // The new value can be read as soon as the call returns.
    proxy.set_discoverable(true).await.unwrap();
    assert!(proxy.discoverable().await.unwrap());
    // Both adapters are on. Off means that none stays on.
    proxy.set_enabled(false).await.unwrap();
    assert!(!proxy.enabled().await.unwrap());
    proxy.set_enabled(true).await.unwrap();
    assert!(proxy.enabled().await.unwrap());

    // Every signal about Enabled had the value of its time.
    eventually("two changes", async || {
        let mut values: Vec<bool> = client
            .changes()
            .iter()
            .filter_map(|change| change.get("Enabled"))
            .map(|value| bool::try_from(value).unwrap())
            .collect();
        values.dedup();
        values.ends_with(&[false, true])
    })
    .await;
}

#[tokio::test]
async fn several_callers_share_a_search() {
    let buses = TestBuses::start();
    let bluez = Bluez::with_phone(&buses).await;
    let (_context, first) = start(&buses, timing()).await;
    let second = Client::new(&buses).await;
    first.available(true).await;

    first.proxy.start_discovery().await.unwrap();
    second.proxy.start_discovery().await.unwrap();
    second.proxy.start_discovery().await.unwrap();
    first.discovering(true).await;
    let hci0 = "/org/bluez/hci0";
    assert_eq!(bluez.count(hci0, "StartDiscovery").await, 1);

    first.proxy.stop_discovery().await.unwrap();
    first.proxy.stop_discovery().await.unwrap();
    assert_eq!(bluez.count(hci0, "StopDiscovery").await, 0);

    // The second caller leaves the bus without a word.
    second.connection.close().await.unwrap();
    first.discovering(false).await;
    assert_eq!(bluez.count(hci0, "StopDiscovery").await, 1);

    // And it can start again.
    first.proxy.start_discovery().await.unwrap();
    first.discovering(true).await;
    first.proxy.stop_discovery().await.unwrap();
    first.discovering(false).await;
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn the_last_quick_toggle_wins() {
    let buses = TestBuses::start();
    let _bluez = Bluez::with_phone(&buses).await;
    let (_context, client) = start(&buses, timing()).await;
    client.available(true).await;
    let proxy = &client.proxy;
    for _ in 0..10 {
        let (off, on) = tokio::join!(proxy.set_enabled(false), proxy.set_enabled(true));
        off.unwrap();
        on.unwrap();
        assert!(proxy.enabled().await.unwrap());
        let (on, off) = tokio::join!(proxy.set_discoverable(true), proxy.set_discoverable(false));
        on.unwrap();
        off.unwrap();
        assert!(!proxy.discoverable().await.unwrap());
    }
}

#[tokio::test]
async fn a_search_goes_on_after_the_adapter_was_off() {
    let buses = TestBuses::start();
    let bluez = Bluez::with_phone(&buses).await;
    let (_context, client) = start(&buses, timing()).await;
    client.available(true).await;
    client.proxy.start_discovery().await.unwrap();
    client.discovering(true).await;
    let hci0 = "/org/bluez/hci0";
    for round in 1..=10 {
        // BlueZ forgets the search when the adapter is turned off.
        let off = nexus_core::dict! { "Powered" => false, "Discovering" => false };
        for properties in [off, nexus_core::dict! { "Powered" => true }] {
            bluez
                .connection
                .call_method(
                    Some("org.bluez"),
                    hci0,
                    Some("org.freedesktop.DBus.Mock"),
                    "UpdateProperties",
                    &("org.bluez.Adapter1", properties),
                )
                .await
                .unwrap();
        }
        // Asking again must not rely on the search that BlueZ forgot.
        if round % 2 == 0 {
            client.proxy.start_discovery().await.unwrap();
        }
        eventually("another search", async || {
            bluez.count(hci0, "StartDiscovery").await > round
        })
        .await;
        client.discovering(true).await;
    }
    client.proxy.stop_discovery().await.unwrap();
    client.discovering(false).await;
}

#[tokio::test]
async fn a_search_ends_by_itself() {
    let buses = TestBuses::start();
    let _bluez = Bluez::with_phone(&buses).await;
    let short = Timing {
        discovery: Duration::from_millis(100),
        ..timing()
    };
    let (_context, client) = start(&buses, short).await;
    client.available(true).await;
    client.proxy.start_discovery().await.unwrap();
    eventually("the search was announced and ended", async || {
        let values: Vec<bool> = client
            .changes()
            .iter()
            .filter_map(|change| change.get("Discovering"))
            .map(|value| bool::try_from(value).unwrap())
            .collect();
        values.ends_with(&[true, false])
    })
    .await;
}

#[tokio::test]
async fn survives_a_restart_of_bluez() {
    let buses = TestBuses::start();
    let mut bluez = Bluez::with_phone(&buses).await;
    let (_context, client) = start(&buses, timing()).await;
    client.phone_has("paired", false).await;
    eventually("the agent is registered", async || {
        bluez.count("/org/bluez", "RegisterAgent").await == 1
    })
    .await;
    client.proxy.start_discovery().await.unwrap();

    bluez.stop();
    client.available(false).await;
    assert!(client.proxy.devices().await.unwrap().is_empty());
    assert_error(client.proxy.start_discovery().await, "NotAvailable");

    let bluez = Bluez::with_phone(&buses).await;
    client.phone_has("paired", false).await;
    eventually("the agent is registered again", async || {
        bluez.count("/org/bluez", "RegisterAgent").await == 1
    })
    .await;
    assert_eq!(bluez.count("/org/bluez", "RequestDefaultAgent").await, 0);
    // The old search does not count for the new daemon.
    client.proxy.start_discovery().await.unwrap();
    client.discovering(true).await;
}
