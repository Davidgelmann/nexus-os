//! A client of the service, and what it hears.
#![allow(dead_code, clippy::unwrap_used, clippy::expect_used, clippy::panic)]

pub mod bluez;

use std::collections::HashMap;
use std::sync::{Arc, Mutex};
use std::time::Duration;

use futures_util::StreamExt;
use nexus_bluetooth::Timing;
use nexus_core::Context;
use nexus_core::bus::SERVICE;
use nexus_core::testing::{TestBuses, eventually};
use zbus::proxy::CacheProperties;
use zbus::{Connection, OwnedVariant, proxy};

pub const PATH: &str = "/io/github/davidgelmann/Nexus1/Bluetooth";
pub const XML: &str =
    include_str!("../../../interfaces/io.github.davidgelmann.Nexus1.Bluetooth.xml");
pub const PHONE: &str = "AA:BB:CC:DD:EE:FF";

pub type Dict = HashMap<String, OwnedVariant>;

#[proxy(
    interface = "io.github.davidgelmann.Nexus1.Bluetooth",
    default_service = "io.github.davidgelmann.Nexus1",
    default_path = "/io/github/davidgelmann/Nexus1/Bluetooth"
)]
pub trait Bluetooth {
    fn start_discovery(&self) -> zbus::Result<()>;
    fn stop_discovery(&self) -> zbus::Result<()>;
    fn pair(&self, address: &str) -> zbus::Result<()>;
    fn cancel_pairing(&self, address: &str) -> zbus::Result<()>;
    fn connect(&self, address: &str) -> zbus::Result<()>;
    fn disconnect(&self, address: &str) -> zbus::Result<()>;
    fn remove(&self, address: &str) -> zbus::Result<()>;
    fn answer_pairing(&self, address: &str, accept: bool, code: &str) -> zbus::Result<()>;
    #[zbus(property)]
    fn available(&self) -> zbus::Result<bool>;
    #[zbus(property)]
    fn enabled(&self) -> zbus::Result<bool>;
    #[zbus(property)]
    fn set_enabled(&self, value: bool) -> zbus::Result<()>;
    #[zbus(property)]
    fn discoverable(&self) -> zbus::Result<bool>;
    #[zbus(property)]
    fn set_discoverable(&self, value: bool) -> zbus::Result<()>;
    #[zbus(property)]
    fn discovering(&self) -> zbus::Result<bool>;
    #[zbus(property)]
    fn devices(&self) -> zbus::Result<Vec<Dict>>;
    #[zbus(signal)]
    fn pairing_requested(&self, address: String, kind: String, code: String) -> zbus::Result<()>;
    #[zbus(signal)]
    fn pairing_ended(&self, address: String) -> zbus::Result<()>;
}

/// Short pauses, and long limits that a test only meets if it sets them.
pub fn timing() -> Timing {
    Timing {
        pause: Duration::from_millis(5),
        retry: Duration::from_millis(1),
        ..Timing::default()
    }
}

pub struct Client {
    pub proxy: BluetoothProxy<'static>,
    pub connection: Connection,
    /// Pairing signals as text, oldest first, such as `confirm 123456`.
    heard: Arc<Mutex<Vec<String>>>,
    /// The contents of all `PropertiesChanged` signals.
    changes: Arc<Mutex<Vec<Dict>>>,
}

impl Client {
    pub async fn new(buses: &TestBuses) -> Self {
        let connection = buses.client().await;
        let proxy = BluetoothProxy::builder(&connection)
            .cache_properties(CacheProperties::No)
            .build()
            .await
            .unwrap();
        let heard = Arc::<Mutex<Vec<String>>>::default();
        let changes = Arc::<Mutex<Vec<Dict>>>::default();
        let mut signals = proxy.inner().receive_all_signals().await.unwrap();
        let log = heard.clone();
        tokio::spawn(async move {
            while let Some(message) = signals.next().await {
                let member = message.header().member().unwrap().to_string();
                let line = if member == "PairingRequested" {
                    let (address, kind, code): (String, String, String) =
                        message.body().deserialize().unwrap();
                    assert_eq!(address, PHONE);
                    format!("{kind} {code}").trim().to_owned()
                } else {
                    let address: String = message.body().deserialize().unwrap();
                    assert_eq!(address, PHONE);
                    "ended".to_owned()
                };
                log.lock().unwrap().push(line);
            }
        });
        let properties = zbus::fdo::PropertiesProxy::builder(&connection)
            .destination(SERVICE)
            .path(PATH)
            .build()
            .await
            .unwrap();
        let mut signals = properties.receive_properties_changed().await.unwrap();
        let log = changes.clone();
        tokio::spawn(async move {
            while let Some(signal) = signals.next().await {
                let args = signal.args().unwrap();
                let changed = args
                    .changed_properties()
                    .iter()
                    .map(|(name, value)| (name.to_string(), OwnedVariant::try_from(value).unwrap()))
                    .collect();
                log.lock().unwrap().push(changed);
            }
        });
        Self {
            proxy,
            connection,
            heard,
            changes,
        }
    }

    pub fn heard(&self) -> Vec<String> {
        self.heard.lock().unwrap().clone()
    }

    pub fn changes(&self) -> Vec<Dict> {
        self.changes.lock().unwrap().clone()
    }

    /// Waits until exactly these pairing signals came.
    pub async fn hears(&self, expected: &[&str]) {
        eventually(&format!("{expected:?}"), async || self.heard() == expected).await;
    }

    pub async fn available(&self, value: bool) {
        eventually(&format!("Available is {value}"), async || {
            self.proxy.available().await.unwrap() == value
        })
        .await;
    }

    pub async fn discovering(&self, value: bool) {
        eventually(&format!("Discovering is {value}"), async || {
            self.proxy.discovering().await.unwrap() == value
        })
        .await;
    }

    /// The device, if the service knows it.
    pub async fn phone(&self) -> Option<Dict> {
        let devices = self.proxy.devices().await.unwrap();
        devices
            .into_iter()
            .find(|device| <&str>::try_from(&device["address"]).unwrap() == PHONE)
    }

    /// Waits until a key of the device has this value.
    pub async fn phone_has(&self, key: &str, value: impl Into<zbus::Variant<'static>>) {
        let value = nexus_core::dict::value(value);
        eventually(&format!("{key} is {value:?}"), async || {
            self.phone().await.is_some_and(|phone| phone[key] == value)
        })
        .await;
    }
}

pub async fn start(buses: &TestBuses, timing: Timing) -> (Context, Client) {
    let context = buses.context().await;
    nexus_bluetooth::start_with(&context, timing).await.unwrap();
    (context, Client::new(buses).await)
}

/// Checks the name of an error, without the prefix of the contract.
#[track_caller]
pub fn assert_error<T: std::fmt::Debug>(result: zbus::Result<T>, name: &str) -> String {
    match result {
        Err(zbus::Error::MethodError(full, text, _)) => {
            assert_eq!(
                full.as_str(),
                format!("io.github.davidgelmann.Nexus1.Error.{name}"),
                "{text:?}"
            );
            text.unwrap_or_default()
        }
        other => panic!("expected {name}, got {other:?}"),
    }
}
