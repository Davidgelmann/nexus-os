//! What the interface shows, and the one place that announces changes.

use std::borrow::Cow;
use std::collections::{BTreeMap, HashMap};

use nexus_core::dict::value;
use nexus_core::{Dict, dict};
use tokio::sync::{Mutex, MutexGuard};
use zbus::names::InterfaceName;
use zbus::object_server::SignalEmitter;
use zbus::{OwnedVariant, Variant};

use crate::backlight::Backlight;
use crate::logind::Action;

pub const INTERFACE: &str = "io.github.davidgelmann.Nexus1.Power";

/// One device with a battery.
#[derive(Clone, Debug, PartialEq)]
pub struct Device {
    pub id: String,
    pub kind: &'static str,
    pub model: String,
    pub percentage: f64,
    pub state: &'static str,
    pub system: bool,
}

/// What UPower reports.
#[derive(Clone, Debug, PartialEq)]
pub struct Batteries {
    pub available: bool,
    pub present: bool,
    pub on_battery: bool,
    pub percentage: f64,
    pub state: &'static str,
    pub seconds_to_empty: i64,
    pub seconds_to_full: i64,
    pub devices: Vec<Device>,
}

impl Default for Batteries {
    fn default() -> Self {
        Self {
            available: false,
            present: false,
            on_battery: false,
            percentage: 0.0,
            state: "unknown",
            seconds_to_empty: 0,
            seconds_to_full: 0,
            devices: Vec::new(),
        }
    }
}

/// What power-profiles-daemon reports.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Profiles {
    /// Empty when there is none.
    pub active: String,
    pub supported: Vec<String>,
}

#[derive(Debug, Default)]
pub struct Snapshot {
    pub batteries: Batteries,
    pub profiles: Profiles,
    pub backlight: Option<Backlight>,
    pub actions: Vec<Action>,
}

impl Snapshot {
    pub fn devices(&self) -> Vec<Dict> {
        let devices = self.batteries.devices.iter();
        devices
            .map(|device| {
                dict! {
                    "id" => device.id.as_str(),
                    "kind" => device.kind,
                    "model" => device.model.as_str(),
                    "percentage" => device.percentage,
                    "state" => device.state,
                    "system" => device.system,
                }
            })
            .collect()
    }

    pub fn brightness(&self) -> f64 {
        self.backlight.as_ref().map_or(0.0, Backlight::fraction)
    }

    pub fn actions(&self) -> Vec<&'static str> {
        self.actions.iter().map(|action| action.name()).collect()
    }

    fn properties(&self) -> BTreeMap<&'static str, OwnedVariant> {
        let batteries = &self.batteries;
        BTreeMap::from([
            ("Available", value(batteries.available)),
            ("HasBattery", value(batteries.present)),
            ("OnBattery", value(batteries.on_battery)),
            ("Percentage", value(batteries.percentage)),
            ("State", value(batteries.state)),
            ("SecondsToEmpty", value(batteries.seconds_to_empty)),
            ("SecondsToFull", value(batteries.seconds_to_full)),
            ("Devices", value(self.devices())),
            ("Profile", value(self.profiles.active.as_str())),
            ("Profiles", value(self.profiles.supported.clone())),
            ("HasBacklight", value(self.backlight.is_some())),
            ("Brightness", value(self.brightness())),
            ("Actions", value(self.actions())),
        ])
    }
}

/// The state that the interface and the watchers share.
#[derive(Debug)]
pub struct Shared {
    snapshot: Mutex<Snapshot>,
    emitter: SignalEmitter<'static>,
}

impl Shared {
    pub fn new(emitter: SignalEmitter<'static>) -> Self {
        Self {
            snapshot: Mutex::default(),
            emitter,
        }
    }

    pub async fn read(&self) -> MutexGuard<'_, Snapshot> {
        self.snapshot.lock().await
    }

    /// Changes the state and announces every property that got another value,
    /// in one signal.
    pub async fn update(&self, change: impl FnOnce(&mut Snapshot)) {
        self.update_except("", change).await;
    }

    /// Like [`Shared::update`], for use in the setter of `property`: zbus
    /// announces that one itself when the setter succeeds.
    pub async fn update_except(&self, property: &str, change: impl FnOnce(&mut Snapshot)) {
        // The lock is held while sending, so that signals keep the order of
        // the changes.
        let mut snapshot = self.snapshot.lock().await;
        let before = snapshot.properties();
        change(&mut snapshot);
        let changed: HashMap<&str, Variant<'_>> = snapshot
            .properties()
            .into_iter()
            .filter(|(name, value)| *name != property && before.get(name) != Some(value))
            .map(|(name, value)| (name, value.into()))
            .collect();
        if changed.is_empty() {
            return;
        }
        let interface = InterfaceName::from_static_str_unchecked(INTERFACE);
        let sent = zbus::fdo::Properties::properties_changed(
            &self.emitter,
            interface,
            changed,
            Cow::Borrowed(&[]),
        );
        if let Err(error) = sent.await {
            tracing::warn!(%error, "cannot announce a change");
        }
    }
}
