//! What BlueZ reports, and the state that clients see.

use std::collections::{BTreeMap, HashMap};

use nexus_core::{Dict, dict};
use zbus::OwnedVariant;
use zbus::names::OwnedUniqueName;

use crate::address::{Address, Peer};

pub type Properties = HashMap<String, OwnedVariant>;
pub type Interfaces = HashMap<String, Properties>;

const ADAPTER: &str = "org.bluez.Adapter1";
const DEVICE: &str = "org.bluez.Device1";
const BATTERY: &str = "org.bluez.Battery1";

#[derive(Clone, Debug, Default, PartialEq)]
struct Adapter {
    powered: bool,
    discoverable: bool,
    discovering: bool,
    /// Changes whenever BlueZ forgot the searches of this adapter: it was
    /// turned off, or it is new.
    epoch: u64,
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Device {
    adapter: String,
    address: String,
    name: String,
    icon: String,
    pub paired: bool,
    pub trusted: bool,
    pub connected: bool,
    rssi: i16,
}

#[derive(Clone, Debug, Default, PartialEq)]
struct Object {
    adapter: Option<Adapter>,
    device: Option<Device>,
    battery: Option<u8>,
}

/// The objects of the running daemon. Without a daemon it is empty.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Model {
    pub owner: Option<OwnedUniqueName>,
    objects: BTreeMap<String, Object>,
    /// The last number that an adapter got as its epoch.
    epochs: u64,
}

/// The properties of the contract.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct State {
    pub available: bool,
    pub enabled: bool,
    pub discoverable: bool,
    pub discovering: bool,
    pub devices: Vec<Dict>,
}

/// Takes a value of the expected type. Anything else counts as missing.
fn read<T: TryFrom<OwnedVariant>>(properties: &Properties, name: &str) -> Option<T> {
    T::try_from(properties.get(name)?.clone()).ok()
}

fn update<T: TryFrom<OwnedVariant>>(target: &mut T, properties: &Properties, name: &str) {
    if let Some(value) = read(properties, name) {
        *target = value;
    }
}

impl Adapter {
    fn apply(&mut self, properties: &Properties) {
        update(&mut self.powered, properties, "Powered");
        update(&mut self.discoverable, properties, "Discoverable");
        update(&mut self.discovering, properties, "Discovering");
    }
}

impl Device {
    fn apply(&mut self, properties: &Properties, invalidated: &[String]) {
        if let Some(adapter) = read::<zbus::OwnedObjectPath>(properties, "Adapter") {
            self.adapter = adapter.as_str().to_owned();
        }
        update(&mut self.address, properties, "Address");
        // Alias is the name that the person chose, else the name of the
        // device, else its address.
        update(&mut self.name, properties, "Alias");
        update(&mut self.icon, properties, "Icon");
        update(&mut self.paired, properties, "Paired");
        update(&mut self.trusted, properties, "Trusted");
        update(&mut self.connected, properties, "Connected");
        update(&mut self.rssi, properties, "RSSI");
        // BlueZ invalidates these when a scan ends or a device has none.
        for name in invalidated {
            match name.as_str() {
                "RSSI" => self.rssi = 0,
                "Icon" => self.icon.clear(),
                _ => {}
            }
        }
    }
}

/// Sorts hci2 before hci10.
fn adapter_order(path: &str) -> (u32, &str) {
    let digits = path.trim_start_matches(|c: char| !c.is_ascii_digit());
    (digits.parse().unwrap_or(u32::MAX), path)
}

impl Model {
    pub fn new(owner: Option<OwnedUniqueName>) -> Self {
        Self {
            owner,
            ..Self::default()
        }
    }

    pub fn add(&mut self, path: &str, interfaces: &Interfaces) {
        for (interface, properties) in interfaces {
            match interface.as_str() {
                ADAPTER => {
                    let mut adapter = Adapter::default();
                    adapter.apply(properties);
                    self.epochs += 1;
                    adapter.epoch = self.epochs;
                    self.object(path).adapter = Some(adapter);
                }
                DEVICE => {
                    let mut device = Device::default();
                    device.apply(properties, &[]);
                    self.object(path).device = Some(device);
                }
                BATTERY => self.object(path).battery = read(properties, "Percentage"),
                _ => {}
            }
        }
    }

    fn object(&mut self, path: &str) -> &mut Object {
        self.objects.entry(path.to_owned()).or_default()
    }

    pub fn remove(&mut self, path: &str, interfaces: &[String]) {
        let Some(object) = self.objects.get_mut(path) else {
            return;
        };
        let mut children = false;
        for interface in interfaces {
            match interface.as_str() {
                ADAPTER => {
                    object.adapter = None;
                    children = true;
                }
                DEVICE => object.device = None,
                BATTERY => object.battery = None,
                _ => {}
            }
        }
        if *object == Object::default() {
            self.objects.remove(path);
        }
        if children {
            // The devices of an adapter go with it, announced or not.
            let below = format!("{path}/");
            self.objects.retain(|path, _| !path.starts_with(&below));
        }
    }

    pub fn change(
        &mut self,
        path: &str,
        interface: &str,
        changed: &Properties,
        invalidated: &[String],
    ) {
        let Some(object) = self.objects.get_mut(path) else {
            return;
        };
        match interface {
            ADAPTER => {
                if let Some(adapter) = &mut object.adapter {
                    let powered = adapter.powered;
                    adapter.apply(changed);
                    if powered && !adapter.powered {
                        self.epochs += 1;
                        adapter.epoch = self.epochs;
                    }
                }
            }
            DEVICE => {
                if let Some(device) = &mut object.device {
                    device.apply(changed, invalidated);
                }
            }
            BATTERY => {
                if let Some(battery) = read(changed, "Percentage") {
                    object.battery = Some(battery);
                } else if invalidated.iter().any(|name| name == "Percentage") {
                    object.battery = None;
                }
            }
            _ => {}
        }
    }

    fn adapters(&self) -> impl Iterator<Item = (&str, &Adapter)> {
        self.objects
            .iter()
            .filter_map(|(path, object)| Some((path.as_str(), object.adapter.as_ref()?)))
    }

    /// The first powered adapter, else the first.
    fn selected(&self) -> Option<(&str, &Adapter)> {
        self.adapters()
            .min_by_key(|(path, adapter)| (!adapter.powered, adapter_order(path)))
    }

    pub fn adapter(&self) -> Option<&str> {
        self.selected().map(|(path, _)| path)
    }

    /// The adapter that can work now.
    pub fn powered_adapter(&self) -> Option<&str> {
        let (path, adapter) = self.selected()?;
        adapter.powered.then_some(path)
    }

    /// The adapter for searches, on or off, with its epoch.
    pub fn search_adapter(&self) -> Option<(&str, u64)> {
        self.selected().map(|(path, adapter)| (path, adapter.epoch))
    }

    pub fn powered_adapters(&self) -> Vec<String> {
        self.adapters()
            .filter(|(_, adapter)| adapter.powered)
            .map(|(path, _)| path.to_owned())
            .collect()
    }

    fn devices(&self) -> impl Iterator<Item = (&str, &Device, Option<u8>)> {
        let adapter = self.adapter();
        self.objects.iter().filter_map(move |(path, object)| {
            let device = object.device.as_ref()?;
            (Some(device.adapter.as_str()) == adapter).then_some((
                path.as_str(),
                device,
                object.battery,
            ))
        })
    }

    /// A device of the selected adapter with its path. A client can still use
    /// the address that the device had when it appeared, which the path keeps.
    pub fn device(&self, address: &Address) -> Option<(&str, &Device)> {
        self.devices()
            .find(|(_, device, _)| device.address.eq_ignore_ascii_case(address.as_str()))
            .or_else(|| {
                self.devices()
                    .find(|(path, ..)| Address::from_path(path).as_ref() == Some(address))
            })
            .map(|(path, device, _)| (path, device))
    }

    /// The device at a path of BlueZ, which can be too new for the model.
    /// `None` if the path is not one of a device.
    pub fn peer(&self, path: &str) -> Option<Peer> {
        let first = Address::from_path(path)?;
        let now = self
            .device_at(path)
            .and_then(|device| Address::parse(&device.address).ok());
        Some(Peer {
            path: path.to_owned(),
            address: now.unwrap_or(first),
        })
    }

    /// A device of any adapter.
    pub fn device_at(&self, path: &str) -> Option<&Device> {
        self.objects.get(path)?.device.as_ref()
    }

    pub fn state(&self) -> State {
        let Some((_, adapter)) = self.selected() else {
            return State::default();
        };
        State {
            available: true,
            enabled: adapter.powered,
            discoverable: adapter.discoverable,
            discovering: adapter.discovering,
            // Paths end in the address, so the order is stable.
            devices: self
                .devices()
                .map(|(_, device, battery)| {
                    dict! {
                        "address" => device.address.as_str(),
                        "name" => device.name.as_str(),
                        "icon" => device.icon.as_str(),
                        "paired" => device.paired,
                        "trusted" => device.trusted,
                        "connected" => device.connected,
                        "battery" => battery.map_or(-1, i32::from),
                        "rssi" => device.rssi,
                    }
                })
                .collect(),
        }
    }
}

#[cfg(test)]
mod tests {
    use zbus::ObjectPath;

    use super::*;

    const HCI0: &str = "/org/bluez/hci0";
    const PHONE: &str = "/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF";

    fn adapter(powered: bool) -> Interfaces {
        Interfaces::from([(ADAPTER.to_owned(), dict! { "Powered" => powered })])
    }

    fn phone(adapter: &str) -> Interfaces {
        Interfaces::from([(
            DEVICE.to_owned(),
            dict! {
                "Adapter" => ObjectPath::try_from(adapter).unwrap(),
                "Address" => "AA:BB:CC:DD:EE:FF",
                "Alias" => "Phone",
                "RSSI" => -40i16,
            },
        )])
    }

    fn model() -> Model {
        let mut model = Model::default();
        model.add(HCI0, &adapter(true));
        model.add(PHONE, &phone(HCI0));
        model
    }

    #[test]
    fn prefers_the_first_powered_adapter() {
        let mut model = Model::default();
        assert_eq!(model.adapter(), None);
        model.add("/org/bluez/hci10", &adapter(false));
        model.add("/org/bluez/hci2", &adapter(false));
        assert_eq!(model.adapter(), Some("/org/bluez/hci2"));
        assert_eq!(model.powered_adapter(), None);
        model.change(
            "/org/bluez/hci10",
            ADAPTER,
            &dict! { "Powered" => true },
            &[],
        );
        assert_eq!(model.powered_adapter(), Some("/org/bluez/hci10"));
    }

    #[test]
    fn devices_have_all_keys_and_types() {
        let state = model().state();
        assert!(state.available && state.enabled);
        let device = &state.devices[0];
        let expected = dict! {
            "address" => "AA:BB:CC:DD:EE:FF",
            "name" => "Phone",
            "icon" => "",
            "paired" => false,
            "trusted" => false,
            "connected" => false,
            "battery" => -1i32,
            "rssi" => -40i16,
        };
        assert_eq!(device, &expected);
    }

    #[test]
    fn follows_battery_and_signal() {
        let mut model = model();
        let battery = Interfaces::from([(BATTERY.to_owned(), dict! { "Percentage" => 80u8 })]);
        model.add(PHONE, &battery);
        model.change(PHONE, DEVICE, &Dict::new(), &["RSSI".into()]);
        let device = &model.state().devices[0];
        assert_eq!(device["battery"], nexus_core::dict::value(80i32));
        assert_eq!(device["rssi"], nexus_core::dict::value(0i16));
        model.change(PHONE, BATTERY, &dict! { "Percentage" => 79u8 }, &[]);
        assert_eq!(
            model.state().devices[0]["battery"],
            nexus_core::dict::value(79i32)
        );
        model.remove(PHONE, &[BATTERY.into()]);
        assert_eq!(
            model.state().devices[0]["battery"],
            nexus_core::dict::value(-1i32)
        );
    }

    #[test]
    fn a_device_can_get_another_address() {
        let mut model = model();
        let real = dict! { "Address" => "11:22:33:44:55:66" };
        model.change(PHONE, DEVICE, &real, &[]);
        for text in ["11:22:33:44:55:66", "AA:BB:CC:DD:EE:FF"] {
            let address = Address::parse(text).unwrap();
            assert_eq!(model.device(&address).unwrap().0, PHONE, "{text}");
        }
        let address = |path| model.peer(path).map(|peer| peer.address.to_string());
        assert_eq!(address(PHONE).unwrap(), "11:22:33:44:55:66");
        let unknown = "/org/bluez/hci0/dev_00_00_00_00_00_01";
        assert_eq!(address(unknown).unwrap(), "00:00:00:00:00:01");
        assert_eq!(address("/org/bluez/hci0/other"), None);
    }

    #[test]
    fn turning_off_starts_a_new_epoch() {
        let mut model = model();
        let (_, first) = model.search_adapter().unwrap();
        model.change(HCI0, ADAPTER, &dict! { "Powered" => false }, &[]);
        let (_, off) = model.search_adapter().unwrap();
        assert_ne!(off, first);
        // A search can start before the signal that the adapter is on.
        model.change(HCI0, ADAPTER, &dict! { "Powered" => true }, &[]);
        assert_eq!(model.search_adapter().unwrap().1, off);
        model.remove(HCI0, &[ADAPTER.into()]);
        model.add(HCI0, &adapter(true));
        assert_ne!(model.search_adapter().unwrap().1, off);
    }

    #[test]
    fn devices_go_with_their_adapter() {
        let mut model = model();
        model.remove(HCI0, &[ADAPTER.into()]);
        assert_eq!(model.state(), State::default());
        model.add(HCI0, &adapter(true));
        assert!(model.state().devices.is_empty());
    }

    #[test]
    fn hides_devices_of_other_adapters() {
        let mut model = model();
        model.add("/org/bluez/hci1", &adapter(true));
        let path = "/org/bluez/hci1/dev_AA_BB_CC_DD_EE_FF";
        model.add(path, &phone("/org/bluez/hci1"));
        assert_eq!(model.state().devices.len(), 1);
        let address = Address::parse("aa:bb:cc:dd:ee:ff").unwrap();
        assert_eq!(model.device(&address).unwrap().0, PHONE);
        assert!(model.device_at(path).is_some());
    }

    #[test]
    fn ignores_wrong_types_and_unknown_objects() {
        let mut model = model();
        let before = model.clone();
        model.change(HCI0, ADAPTER, &dict! { "Powered" => "yes" }, &[]);
        model.change(
            "/org/bluez/hci7",
            ADAPTER,
            &dict! { "Powered" => true },
            &[],
        );
        model.remove("/org/bluez/hci7", &[ADAPTER.into()]);
        assert_eq!(model, before);
    }
}
