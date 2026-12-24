//! Batteries, from UPower.

use nexus_core::{Dict, Result};
use zbus::{Connection, OwnedObjectPath, proxy};

use crate::bus::{PropertiesProxy, answer, take};
use crate::state::{Batteries, Device, Snapshot};
use crate::watch::Source;

const PATH: &str = "/org/freedesktop/UPower";
const DEVICE: &str = "org.freedesktop.UPower.Device";
/// All batteries of the computer in one. UPower documents this path as fixed.
const DISPLAY_DEVICE: &str = "/org/freedesktop/UPower/devices/DisplayDevice";

const LINE_POWER: u32 = 1;
const BATTERY: u32 = 2;

#[proxy(
    interface = "org.freedesktop.UPower",
    default_service = "org.freedesktop.UPower",
    default_path = "/org/freedesktop/UPower"
)]
trait UPower {
    fn enumerate_devices(&self) -> zbus::Result<Vec<OwnedObjectPath>>;
}

#[derive(Debug)]
pub struct UPower;

impl Source for UPower {
    const NAME: &'static str = "org.freedesktop.UPower";
    const PATH: &'static str = PATH;
    type Data = Batteries;

    async fn load(system: &Connection) -> Result<Batteries> {
        let mut daemon = properties(system, PATH, Self::NAME).await?;
        let display = properties(system, DISPLAY_DEVICE, DEVICE).await?;
        let paths =
            answer(async { UPowerProxy::new(system).await?.enumerate_devices().await }).await?;
        let mut devices = Vec::new();
        for path in paths {
            match properties(system, path.as_str(), DEVICE).await {
                Ok(found) => devices.extend(device(path.as_str(), found)),
                // It was unplugged after the list was made.
                Err(error) => tracing::debug!(%error, %path, "skipping a device"),
            }
        }
        let on_battery = take(&mut daemon, "OnBattery").unwrap_or_default();
        Ok(batteries(on_battery, display, devices))
    }

    fn apply(snapshot: &mut Snapshot, data: Option<Batteries>) {
        snapshot.batteries = data.unwrap_or_default();
    }
}

async fn properties(system: &Connection, path: &str, interface: &str) -> Result<Dict> {
    answer(async {
        PropertiesProxy::new(system, UPower::NAME, path)
            .await?
            .get_all(interface)
            .await
    })
    .await
}

fn batteries(on_battery: bool, mut display: Dict, mut devices: Vec<Device>) -> Batteries {
    // The computer's own batteries first, then a fixed order.
    devices.sort_by(|a, b| b.system.cmp(&a.system).then_with(|| a.id.cmp(&b.id)));
    let base = Batteries {
        available: true,
        on_battery,
        devices,
        ..Batteries::default()
    };
    // Without a battery of its own, the display device is empty or a UPS.
    let kind: u32 = take(&mut display, "Type").unwrap_or_default();
    if kind != BATTERY || !take(&mut display, "IsPresent").unwrap_or(false) {
        return base;
    }
    let seconds = |display: &mut Dict, name| take::<i64>(display, name).unwrap_or_default().max(0);
    Batteries {
        present: true,
        percentage: percentage(&mut display),
        state: state(&mut display),
        seconds_to_empty: seconds(&mut display, "TimeToEmpty"),
        seconds_to_full: seconds(&mut display, "TimeToFull"),
        ..base
    }
}

/// `None` for power supplies without a battery and for empty battery bays.
fn device(path: &str, mut found: Dict) -> Option<Device> {
    let kind: u32 = take(&mut found, "Type").unwrap_or_default();
    if kind == LINE_POWER || !take(&mut found, "IsPresent").unwrap_or(false) {
        return None;
    }
    Some(Device {
        id: path.rsplit('/').next().unwrap_or(path).to_owned(),
        kind: kind_name(kind),
        model: take(&mut found, "Model").unwrap_or_default(),
        percentage: percentage(&mut found),
        state: state(&mut found),
        system: take(&mut found, "PowerSupply").unwrap_or_default(),
    })
}

fn percentage(properties: &mut Dict) -> f64 {
    let value: f64 = take(properties, "Percentage").unwrap_or_default();
    if value.is_finite() {
        value.clamp(0.0, 100.0)
    } else {
        0.0
    }
}

fn state(properties: &mut Dict) -> &'static str {
    match take::<u32>(properties, "State") {
        Some(1) => "charging",
        Some(2) => "discharging",
        Some(3) => "empty",
        Some(4) => "full",
        Some(5) => "pending-charge",
        Some(6) => "pending-discharge",
        _ => "unknown",
    }
}

/// The names that UPower itself uses.
fn kind_name(kind: u32) -> &'static str {
    match kind {
        2 => "battery",
        3 => "ups",
        4 => "monitor",
        5 => "mouse",
        6 => "keyboard",
        7 => "pda",
        8 => "phone",
        9 => "media-player",
        10 => "tablet",
        11 => "computer",
        12 => "gaming-input",
        13 => "pen",
        14 => "touchpad",
        15 => "modem",
        16 => "network",
        17 => "headset",
        18 => "speakers",
        19 => "headphones",
        20 => "video",
        21 => "other-audio",
        22 => "remote-control",
        23 => "printer",
        24 => "scanner",
        25 => "camera",
        26 => "wearable",
        27 => "toy",
        28 => "bluetooth-generic",
        _ => "unknown",
    }
}

#[cfg(test)]
mod tests {
    use nexus_core::dict;

    use super::*;

    #[test]
    fn reads_a_mouse() {
        let found = dict! {
            "Type" => 5u32, "IsPresent" => true, "Model" => "MX", "Percentage" => 55.0,
            "State" => 2u32, "PowerSupply" => false,
        };
        let expected = Device {
            id: "mouse_1".into(),
            kind: "mouse",
            model: "MX".into(),
            percentage: 55.0,
            state: "discharging",
            system: false,
        };
        assert_eq!(
            device("/org/freedesktop/UPower/devices/mouse_1", found),
            Some(expected)
        );
    }

    #[test]
    fn skips_what_has_no_battery() {
        let mains = dict! { "Type" => 1u32, "IsPresent" => true };
        assert_eq!(device("/ac", mains), None);
        let empty_bay = dict! { "Type" => 2u32, "IsPresent" => false };
        assert_eq!(device("/bay", empty_bay), None);
        assert_eq!(device("/nothing", dict! {}), None);
    }

    #[test]
    fn a_ups_is_not_a_battery_of_the_computer() {
        let display = dict! { "Type" => 3u32, "IsPresent" => true, "Percentage" => 90.0 };
        let result = batteries(false, display, Vec::new());
        assert!(result.available && !result.present);
        assert_eq!(result.percentage, 0.0);
    }

    #[test]
    fn corrects_impossible_values() {
        let display = dict! {
            "Type" => 2u32, "IsPresent" => true, "Percentage" => 104.0, "State" => 77u32,
            "TimeToEmpty" => -5i64,
        };
        let result = batteries(true, display, Vec::new());
        assert_eq!(
            (result.percentage, result.state, result.seconds_to_empty),
            (100.0, "unknown", 0)
        );
        assert_eq!(percentage(&mut dict! { "Percentage" => f64::NAN }), 0.0);
    }

    #[test]
    fn sorts_devices() {
        let make = |id: &str, system| Device {
            id: id.into(),
            kind: "battery",
            model: String::new(),
            percentage: 1.0,
            state: "full",
            system,
        };
        let devices = vec![make("a", false), make("c", true), make("b", true)];
        let result = batteries(false, dict! {}, devices);
        let ids: Vec<_> = result.devices.iter().map(|device| &device.id).collect();
        assert_eq!(ids, ["b", "c", "a"]);
    }
}
