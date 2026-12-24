//! A copy of NetworkManager's objects, and what NEXUS shows of them.

use std::collections::{BTreeMap, HashMap};

use nexus_core::{Dict, dict};
use zbus::{OwnedVariant, Variant};

use crate::nm::{self, Settings};
use crate::wifi::Security;

type Interfaces = HashMap<String, Dict>;

/// The active connection state "activated" (NMActiveConnectionState).
pub const ACTIVATED: u32 = 2;
/// Infrastructure mode of access points (NM80211Mode). The others are ad hoc
/// networks and the hotspot of this computer.
const INFRASTRUCTURE: u32 = 2;
const WIFI_DEVICE: u32 = 2;
/// Loopback and Wi-Fi Direct (NMDeviceType), which are no networks to show.
const INTERNAL_DEVICES: [u32; 2] = [32, 30];
/// Profiles that NetworkManager made up for something that others configured:
/// generated, volatile or external (NMSettingsConnectionFlags).
const NOT_SAVED: u32 = 0x2 | 0x4 | 0x8;

/// The parts of a saved profile that NEXUS needs. It never holds secrets.
#[derive(Clone, Debug, PartialEq)]
pub struct Profile {
    pub uuid: String,
    pub name: String,
    pub kind: String,
    pub autoconnect: bool,
    pub ssid: Vec<u8>,
    pub security: Security,
    /// Joins a network, unlike a profile for a hotspot.
    pub joins: bool,
    /// When it was last used, in seconds since 1970.
    pub used: u64,
}

impl Profile {
    pub fn from_settings(settings: &Settings) -> Self {
        let get = |section: &str, key: &str| settings.get(section)?.get(key);
        let text = |section, key| get(section, key).and_then(text).unwrap_or_default();
        let mode = text("802-11-wireless", "mode");
        Self {
            uuid: text("connection", "uuid"),
            name: text("connection", "id"),
            kind: text("connection", "type"),
            // The key is absent while it has the default value, which is true.
            autoconnect: get("connection", "autoconnect")
                .and_then(|value| bool::try_from(value).ok())
                .unwrap_or(true),
            ssid: get("802-11-wireless", "ssid")
                .and_then(bytes)
                .unwrap_or_default(),
            security: Security::from_settings(settings),
            joins: mode.is_empty() || mode == "infrastructure",
            used: get("connection", "timestamp")
                .and_then(|value| u64::try_from(value).ok())
                .unwrap_or_default(),
        }
    }
}

/// One radio that a Wi-Fi adapter hears.
#[derive(Clone, Debug, PartialEq)]
pub struct Radio {
    pub path: String,
    pub device: String,
    pub ssid: Vec<u8>,
    pub strength: u8,
    pub frequency: u32,
    pub security: Security,
    /// Flags, WpaFlags and RsnFlags. A radio can offer more than `security`.
    pub flags: (u32, u32, u32),
}

impl Radio {
    fn suits(&self, profile: &Profile) -> bool {
        let (flags, wpa, rsn) = self.flags;
        self.ssid == profile.ssid && profile.security.accepts(flags, wpa, rsn)
    }
}

/// What is known about a network that a client wants to join.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct WifiTarget {
    pub radio: Option<Radio>,
    /// Path of the saved profile.
    pub profile: Option<String>,
    /// The security of the profile, if no radio in range has it. The network
    /// has changed then, or another one uses its name.
    pub mismatch: Option<Security>,
    pub active: bool,
}

/// The radio that stands for all radios with the same name.
struct Choice<'a> {
    radio: Radio,
    /// Path and contents of the saved profile.
    profile: Option<(&'a str, &'a Profile)>,
    /// The radio has the security of the profile.
    suits: bool,
}

/// One entry of the `AccessPoints` property.
#[derive(Clone, Debug, PartialEq)]
pub struct Network {
    pub ssid: String,
    pub strength: u8,
    pub security: Security,
    pub frequency: u32,
    pub active: bool,
    pub saved: bool,
}

#[derive(Clone, Debug, PartialEq, Eq, PartialOrd, Ord)]
pub struct Connection {
    pub name: String,
    pub uuid: String,
    pub kind: &'static str,
    pub active: bool,
    pub autoconnect: bool,
    pub device: String,
}

#[derive(Clone, Debug, PartialEq, Eq, PartialOrd, Ord)]
pub struct Device {
    pub name: String,
    pub kind: &'static str,
    pub state: &'static str,
    pub hardware_address: String,
    pub addresses: Vec<String>,
}

/// The values of all properties.
#[derive(Clone, Debug, PartialEq)]
pub struct Snapshot {
    pub available: bool,
    pub state: &'static str,
    pub connectivity: &'static str,
    pub primary_type: &'static str,
    pub primary_name: String,
    pub primary_strength: u8,
    pub networking_enabled: bool,
    pub wifi_available: bool,
    pub wifi_enabled: bool,
    pub access_points: Vec<Network>,
    pub connections: Vec<Connection>,
    pub devices: Vec<Device>,
}

impl Default for Snapshot {
    /// Without NetworkManager.
    fn default() -> Self {
        Self {
            available: false,
            state: "unknown",
            connectivity: "unknown",
            primary_type: "",
            primary_name: String::new(),
            primary_strength: 0,
            networking_enabled: false,
            wifi_available: false,
            wifi_enabled: false,
            access_points: Vec::new(),
            connections: Vec::new(),
            devices: Vec::new(),
        }
    }
}

impl Snapshot {
    pub fn access_points(&self) -> Vec<Dict> {
        let entry = |network: &Network| {
            dict! {
                "ssid" => network.ssid.as_str(),
                "strength" => network.strength,
                "security" => network.security.name(),
                "frequency" => network.frequency,
                "active" => network.active,
                "saved" => network.saved,
            }
        };
        self.access_points.iter().map(entry).collect()
    }

    pub fn connections(&self) -> Vec<Dict> {
        let entry = |connection: &Connection| {
            dict! {
                "uuid" => connection.uuid.as_str(),
                "name" => connection.name.as_str(),
                "type" => connection.kind,
                "active" => connection.active,
                "autoconnect" => connection.autoconnect,
                "device" => connection.device.as_str(),
            }
        };
        self.connections.iter().map(entry).collect()
    }

    pub fn devices(&self) -> Vec<Dict> {
        let entry = |device: &Device| {
            dict! {
                "name" => device.name.as_str(),
                "type" => device.kind,
                "state" => device.state,
                "hardwareAddress" => device.hardware_address.as_str(),
                "addresses" => device.addresses.clone(),
            }
        };
        self.devices.iter().map(entry).collect()
    }

    /// The properties that differ from `old`, by their D-Bus names.
    pub fn changes(&self, old: &Self) -> HashMap<&'static str, Variant<'static>> {
        let mut changes = HashMap::new();
        macro_rules! compare {
            ($($name:literal: $field:ident => $value:expr),* $(,)?) => {
                $(if self.$field != old.$field {
                    changes.insert($name, Variant::from($value));
                })*
            };
        }
        compare! {
            "Available": available => self.available,
            "State": state => self.state,
            "Connectivity": connectivity => self.connectivity,
            "PrimaryType": primary_type => self.primary_type,
            "PrimaryName": primary_name => self.primary_name.clone(),
            "PrimaryStrength": primary_strength => self.primary_strength,
            "NetworkingEnabled": networking_enabled => self.networking_enabled,
            "WifiAvailable": wifi_available => self.wifi_available,
            "WifiEnabled": wifi_enabled => self.wifi_enabled,
            "AccessPoints": access_points => self.access_points(),
            "Connections": connections => self.connections(),
            "Devices": devices => self.devices(),
        }
        changes
    }

    /// True if only the radio signals differ, which change all the time.
    pub fn differs_only_in_strength(&self, other: &Self) -> bool {
        let steady = |snapshot: &Self| {
            let mut snapshot = snapshot.clone();
            snapshot.primary_strength = 0;
            for network in &mut snapshot.access_points {
                network.strength = 0;
                // The strongest radio of a network gives this value.
                network.frequency = 0;
            }
            snapshot.access_points.sort_by(|a, b| a.ssid.cmp(&b.ssid));
            snapshot
        };
        self != other && steady(self) == steady(other)
    }
}

/// The objects of NetworkManager by path, as the object manager reports them.
#[derive(Debug, Default)]
pub struct Model {
    objects: HashMap<String, Interfaces>,
    /// Settings are not properties, so they are loaded one by one.
    profiles: HashMap<String, Profile>,
}

impl Model {
    pub fn add(&mut self, path: String, interfaces: Interfaces) {
        self.objects.entry(path).or_default().extend(interfaces);
    }

    pub fn remove(&mut self, path: &str, interfaces: &[String]) {
        let Some(object) = self.objects.get_mut(path) else {
            return;
        };
        object.retain(|name, _| !interfaces.contains(name));
        if !object.contains_key(nm::PROFILE) {
            self.profiles.remove(path);
        }
        if object.is_empty() {
            self.objects.remove(path);
        }
    }

    pub fn change(&mut self, path: &str, interface: &str, changed: Dict, invalidated: &[String]) {
        // An unknown object was removed, or its InterfacesAdded is still to come.
        if let Some(properties) = self
            .objects
            .get_mut(path)
            .and_then(|object| object.get_mut(interface))
        {
            properties.retain(|name, _| !invalidated.contains(name));
            properties.extend(changed);
        }
    }

    /// Ignores a profile that was deleted while its settings were on the way.
    pub fn set_profile(&mut self, path: String, profile: Profile) {
        if self.has(&path, nm::PROFILE) {
            self.profiles.insert(path, profile);
        }
    }

    pub fn remove_profile(&mut self, path: &str) {
        self.profiles.remove(path);
    }

    pub fn has(&self, path: &str, interface: &str) -> bool {
        self.objects
            .get(path)
            .is_some_and(|object| object.contains_key(interface))
    }

    /// Paths of the objects with this interface, in a stable order.
    pub fn with_interface(&self, interface: &str) -> Vec<&str> {
        let mut paths: Vec<_> = self
            .objects
            .iter()
            .filter(|(_, object)| object.contains_key(interface))
            .map(|(path, _)| path.as_str())
            .collect();
        paths.sort_unstable();
        paths
    }

    fn property(&self, path: &str, interface: &str, name: &str) -> Option<&OwnedVariant> {
        self.objects.get(path)?.get(interface)?.get(name)
    }

    fn number(&self, path: &str, interface: &str, name: &str) -> u32 {
        self.property(path, interface, name)
            .and_then(|value| u32::try_from(value).ok())
            .unwrap_or_default()
    }

    fn flag(&self, path: &str, interface: &str, name: &str) -> bool {
        self.property(path, interface, name)
            .and_then(|value| bool::try_from(value).ok())
            .unwrap_or_default()
    }

    fn text(&self, path: &str, interface: &str, name: &str) -> String {
        self.property(path, interface, name)
            .and_then(text)
            .unwrap_or_default()
    }

    /// The object that a property points to. NetworkManager uses "/" for none.
    fn object(&self, path: &str, interface: &str, name: &str) -> Option<&str> {
        object_path(self.property(path, interface, name)?)
    }

    fn list(&self, path: &str, interface: &str, name: &str) -> Vec<&str> {
        self.property(path, interface, name)
            .map(object_paths)
            .unwrap_or_default()
    }

    /// The Wi-Fi switch in software and, where one exists, in hardware.
    pub fn wifi_switches(&self) -> (bool, bool) {
        let switch = |name| self.flag(nm::MANAGER_PATH, nm::MANAGER, name);
        (switch("WirelessEnabled"), switch("WirelessHardwareEnabled"))
    }

    /// The switch for all networks.
    pub fn networking(&self) -> bool {
        self.flag(nm::MANAGER_PATH, nm::MANAGER, "NetworkingEnabled")
    }

    pub fn wifi_devices(&self) -> Vec<&str> {
        self.with_interface(nm::DEVICE)
            .into_iter()
            .filter(|path| self.number(path, nm::DEVICE, "DeviceType") == WIFI_DEVICE)
            .collect()
    }

    /// Everything that the adapters hear, except networks that hide their name.
    fn radios(&self) -> Vec<Radio> {
        let mut radios = Vec::new();
        for device in self.wifi_devices() {
            for path in self.list(device, nm::WIRELESS, "AccessPoints") {
                let number = |name| self.number(path, nm::ACCESS_POINT, name);
                let ssid = self
                    .property(path, nm::ACCESS_POINT, "Ssid")
                    .and_then(bytes)
                    .unwrap_or_default();
                // Some routers send zeros instead of an empty name.
                if ssid.iter().all(|byte| *byte == 0) || number("Mode") != INFRASTRUCTURE {
                    continue;
                }
                let flags = (number("Flags"), number("WpaFlags"), number("RsnFlags"));
                radios.push(Radio {
                    path: path.to_owned(),
                    device: device.to_owned(),
                    ssid,
                    strength: self
                        .property(path, nm::ACCESS_POINT, "Strength")
                        .and_then(|value| u8::try_from(value).ok())
                        .unwrap_or_default()
                        .min(100),
                    frequency: number("Frequency"),
                    security: Security::from_flags(flags.0, flags.1, flags.2),
                    flags,
                });
            }
        }
        radios
    }

    /// Active connections that are really up, not still connecting.
    fn active(&self) -> impl Iterator<Item = &str> {
        self.with_interface(nm::ACTIVE)
            .into_iter()
            .filter(|path| self.number(path, nm::ACTIVE, "State") == ACTIVATED)
    }

    /// The access point that an active connection uses now.
    fn active_radio(&self, active: &str) -> Option<&str> {
        self.list(active, nm::ACTIVE, "Devices")
            .into_iter()
            // The device follows when the adapter moves to another radio of the
            // same network. SpecificObject keeps the first one.
            .find_map(|device| self.object(device, nm::WIRELESS, "ActiveAccessPoint"))
            .or_else(|| self.object(active, nm::ACTIVE, "SpecificObject"))
            .filter(|path| self.has(path, nm::ACCESS_POINT))
    }

    /// True for a profile that someone set up, so not for "docker0" and the like.
    fn is_saved(&self, path: &str, profile: &Profile) -> bool {
        self.number(path, nm::PROFILE, "Flags") & NOT_SAVED == 0 && profile.kind != "loopback"
    }

    fn saved_wifi(&self) -> impl Iterator<Item = (&str, &Profile)> {
        self.profiles
            .iter()
            .map(|(path, profile)| (path.as_str(), profile))
            .filter(|(path, profile)| {
                profile.kind == "802-11-wireless" && profile.joins && self.is_saved(path, profile)
            })
    }

    /// Picks one of the radios that `AccessPoints` shows under one name.
    ///
    /// Anyone can send out any name, so the strongest radio must not decide.
    /// Radios with the security of the saved profile come first. For a network
    /// that is not saved, the best protected radios win. Strength only counts
    /// among equals.
    fn choose(&self, name: &str, mut radios: Vec<Radio>) -> Option<Choice<'_>> {
        // The exact name goes before one that only looks alike as text.
        if radios.iter().any(|radio| radio.ssid == name.as_bytes()) {
            radios.retain(|radio| radio.ssid == name.as_bytes());
        }
        let suits = |profile: &Profile| radios.iter().any(|radio| radio.suits(profile));
        let profile = self
            .saved_wifi()
            .filter(|(_, profile)| radios.iter().any(|radio| radio.ssid == profile.ssid))
            .max_by_key(|(path, profile)| (suits(profile), profile.used, *path));
        let suits = profile.is_some_and(|(_, profile)| suits(profile));
        if let Some((_, profile)) = profile {
            radios.retain(|radio| radio.ssid == profile.ssid && (!suits || radio.suits(profile)));
        }
        let radio = radios.into_iter().max_by_key(|radio| {
            // All radios that suit the profile are equally good.
            let preference = if suits {
                0
            } else {
                radio.security.preference()
            };
            (preference, radio.strength)
        })?;
        Some(Choice {
            radio,
            profile,
            suits,
        })
    }

    /// Finds a network by the name that `AccessPoints` shows. A name that is no
    /// valid UTF-8 still leads to the right bytes.
    pub fn wifi_target(&self, name: &str) -> WifiTarget {
        let mut radios = self.radios();
        radios.retain(|radio| display_name(&radio.ssid) == name);
        let Some(choice) = self.choose(name, radios) else {
            let profile = self
                .saved_wifi()
                .filter(|(_, profile)| display_name(&profile.ssid) == name)
                .max_by_key(|(path, profile)| (profile.used, *path));
            return WifiTarget {
                profile: profile.map(|(path, _)| path.to_owned()),
                ..WifiTarget::default()
            };
        };
        let active = self
            .active()
            .filter_map(|active| self.active_radio(active))
            .filter_map(|path| self.property(path, nm::ACCESS_POINT, "Ssid"))
            .filter_map(bytes)
            .any(|bytes| bytes == choice.radio.ssid);
        WifiTarget {
            radio: Some(choice.radio),
            profile: choice.profile.map(|(path, _)| path.to_owned()),
            mismatch: choice
                .profile
                .filter(|_| !choice.suits)
                .map(|(_, profile)| profile.security),
            active,
        }
    }

    /// Without its check, NetworkManager reports full connectivity as soon as
    /// there is a route, so the internet may still be out of reach.
    fn connectivity(&self) -> &'static str {
        let unchecked = ["ConnectivityCheckAvailable", "ConnectivityCheckEnabled"]
            .into_iter()
            .filter_map(|name| self.property(nm::MANAGER_PATH, nm::MANAGER, name))
            .any(|value| bool::try_from(value).is_ok_and(|checks| !checks));
        match connectivity_name(self.number(nm::MANAGER_PATH, nm::MANAGER, "Connectivity")) {
            "full" if unchecked => "unknown",
            name => name,
        }
    }

    pub fn snapshot(&self) -> Snapshot {
        let manager = |name| self.number(nm::MANAGER_PATH, nm::MANAGER, name);
        let (enabled, allowed) = self.wifi_switches();
        let mut snapshot = Snapshot {
            available: true,
            state: state_name(manager("State")),
            connectivity: self.connectivity(),
            networking_enabled: self.networking(),
            wifi_available: !self.wifi_devices().is_empty(),
            wifi_enabled: enabled && allowed,
            access_points: self.networks(),
            connections: self.connections(),
            devices: self.devices(),
            ..Snapshot::default()
        };
        if let Some(primary) = self
            .object(nm::MANAGER_PATH, nm::MANAGER, "PrimaryConnection")
            .filter(|path| self.has(path, nm::ACTIVE))
        {
            snapshot.primary_type = connection_type(&self.text(primary, nm::ACTIVE, "Type"));
            snapshot.primary_name = self.text(primary, nm::ACTIVE, "Id");
            if snapshot.primary_type == "wifi" {
                snapshot.primary_strength = self
                    .active_radio(primary)
                    .and_then(|path| self.property(path, nm::ACCESS_POINT, "Strength"))
                    .and_then(|value| u8::try_from(value).ok())
                    .unwrap_or_default()
                    .min(100);
            }
        }
        snapshot
    }

    fn networks(&self) -> Vec<Network> {
        let active: Vec<_> = self
            .active()
            .filter_map(|active| self.active_radio(active))
            .collect();
        let mut names: BTreeMap<String, Vec<Radio>> = BTreeMap::new();
        for radio in self.radios() {
            names
                .entry(display_name(&radio.ssid))
                .or_default()
                .push(radio);
        }
        let mut networks: Vec<_> = names
            .into_iter()
            .filter_map(|(ssid, radios)| {
                let active = radios
                    .iter()
                    .any(|radio| active.contains(&radio.path.as_str()));
                let choice = self.choose(&ssid, radios)?;
                Some(Network {
                    ssid,
                    strength: choice.radio.strength,
                    security: choice.radio.security,
                    frequency: choice.radio.frequency,
                    active,
                    saved: choice.profile.is_some(),
                })
            })
            .collect();
        // Stable, so equally strong networks stay in the order of their names.
        networks.sort_by_key(|network| std::cmp::Reverse(network.strength));
        networks
    }

    fn connections(&self) -> Vec<Connection> {
        let mut connections: Vec<_> = self
            .profiles
            .iter()
            .filter(|(path, profile)| self.is_saved(path, profile))
            .map(|(_, profile)| {
                let active = self
                    .active()
                    .find(|path| self.text(path, nm::ACTIVE, "Uuid") == profile.uuid);
                Connection {
                    name: profile.name.clone(),
                    uuid: profile.uuid.clone(),
                    kind: connection_type(&profile.kind),
                    active: active.is_some(),
                    autoconnect: profile.autoconnect,
                    device: active
                        .and_then(|path| {
                            self.list(path, nm::ACTIVE, "Devices")
                                .first()
                                .map(|device| self.text(device, nm::DEVICE, "Interface"))
                        })
                        .unwrap_or_default(),
                }
            })
            .collect();
        connections.sort_unstable();
        connections
    }

    fn devices(&self) -> Vec<Device> {
        let mut devices: Vec<_> = self
            .with_interface(nm::DEVICE)
            .into_iter()
            .filter_map(|path| {
                let kind = self.number(path, nm::DEVICE, "DeviceType");
                if INTERNAL_DEVICES.contains(&kind) {
                    return None;
                }
                let mut hardware_address = self.text(path, nm::DEVICE, "HwAddress");
                if hardware_address.is_empty() {
                    // Before NetworkManager 1.24 only these had the address.
                    hardware_address = [nm::WIRELESS, nm::WIRED]
                        .iter()
                        .map(|interface| self.text(path, interface, "HwAddress"))
                        .find(|address| !address.is_empty())
                        .unwrap_or_default();
                }
                let mut addresses = self.addresses(path, "Ip4Config", nm::IP4);
                addresses.extend(self.addresses(path, "Ip6Config", nm::IP6));
                Some(Device {
                    name: self.text(path, nm::DEVICE, "Interface"),
                    kind: device_type(kind),
                    state: device_state_name(self.number(path, nm::DEVICE, "State")),
                    hardware_address,
                    addresses,
                })
            })
            .collect();
        devices.sort_unstable();
        devices
    }

    fn addresses(&self, device: &str, config: &str, interface: &str) -> Vec<String> {
        self.object(device, nm::DEVICE, config)
            .and_then(|config| self.property(config, interface, "AddressData"))
            .and_then(|value| Vec::<Dict>::try_from(value.clone()).ok())
            .unwrap_or_default()
            .iter()
            .filter_map(|entry| entry.get("address").and_then(text))
            .collect()
    }
}

/// A network name for people. Names are bytes that need not be text.
fn display_name(ssid: &[u8]) -> String {
    String::from_utf8_lossy(ssid).into_owned()
}

fn text(value: &OwnedVariant) -> Option<String> {
    <&str>::try_from(value).ok().map(str::to_owned)
}

fn bytes(value: &OwnedVariant) -> Option<Vec<u8>> {
    Vec::try_from(value.clone()).ok()
}

fn object_path<'a>(value: &'a Variant<'_>) -> Option<&'a str> {
    match value {
        Variant::ObjectPath(path) if path.as_str() != "/" => Some(path.as_str()),
        _ => None,
    }
}

pub fn object_paths(value: &OwnedVariant) -> Vec<&str> {
    match &**value {
        Variant::Array(array) => array.iter().filter_map(object_path).collect(),
        _ => Vec::new(),
    }
}

/// NMState.
fn state_name(state: u32) -> &'static str {
    match state {
        10 => "asleep",
        // 30 is disconnecting.
        20 | 30 => "disconnected",
        40 => "connecting",
        50 => "connected-local",
        60 => "connected-site",
        70 => "connected",
        _ => "unknown",
    }
}

/// NMConnectivityState.
fn connectivity_name(connectivity: u32) -> &'static str {
    match connectivity {
        1 => "none",
        2 => "portal",
        3 => "limited",
        4 => "full",
        _ => "unknown",
    }
}

/// NMDeviceType, in the words that the contract uses for connections.
fn device_type(kind: u32) -> &'static str {
    match kind {
        // Ethernet and veth.
        1 | 20 => "ethernet",
        WIFI_DEVICE => "wifi",
        // tun and WireGuard.
        16 | 29 => "vpn",
        _ => "other",
    }
}

fn connection_type(kind: &str) -> &'static str {
    match kind {
        "" => "",
        "802-11-wireless" => "wifi",
        "802-3-ethernet" => "ethernet",
        "vpn" | "wireguard" => "vpn",
        _ => "other",
    }
}

/// NMDeviceState.
fn device_state_name(state: u32) -> &'static str {
    match state {
        10 => "unmanaged",
        20 => "unavailable",
        30 => "disconnected",
        40..=90 => "connecting",
        100 => "connected",
        110 => "disconnecting",
        120 => "failed",
        _ => "unknown",
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const WLAN: &str = "/org/freedesktop/NetworkManager/Devices/1";

    fn path(path: &str) -> zbus::ObjectPath<'static> {
        path.to_owned().try_into().unwrap()
    }

    /// A model with one Wi-Fi adapter that hears these networks.
    fn model(networks: &[(&[u8], u8, u32)]) -> Model {
        let mut model = Model::default();
        let mut paths = Vec::new();
        for (index, (ssid, strength, rsn)) in networks.iter().enumerate() {
            let name = format!("/ap/{index}");
            paths.push(path(&name));
            let properties = dict! {
                "Ssid" => ssid.to_vec(),
                "Strength" => *strength,
                "Frequency" => 2412u32 + index as u32,
                "Mode" => INFRASTRUCTURE,
                "Flags" => 0u32,
                "WpaFlags" => 0u32,
                "RsnFlags" => *rsn,
            };
            model.add(
                name,
                Interfaces::from([(nm::ACCESS_POINT.to_owned(), properties)]),
            );
        }
        let device =
            dict! { "DeviceType" => WIFI_DEVICE, "Interface" => "wlan0", "State" => 100u32 };
        let wireless = dict! { "AccessPoints" => paths };
        model.add(
            WLAN.to_owned(),
            Interfaces::from([
                (nm::DEVICE.to_owned(), device),
                (nm::WIRELESS.to_owned(), wireless),
            ]),
        );
        model
    }

    fn save(model: &mut Model, path: &str, ssid: &[u8], used: u64) {
        save_with(model, path, ssid, used, Security::None);
    }

    fn save_with(model: &mut Model, path: &str, ssid: &[u8], used: u64, security: Security) {
        model.add(
            path.to_owned(),
            Interfaces::from([(nm::PROFILE.to_owned(), dict! { "Flags" => 0u32 })]),
        );
        let profile = Profile {
            uuid: path.to_owned(),
            name: "saved".into(),
            kind: "802-11-wireless".into(),
            autoconnect: true,
            ssid: ssid.to_vec(),
            security,
            joins: true,
            used,
        };
        model.set_profile(path.to_owned(), profile);
    }

    fn connect(model: &mut Model, radio: &str, state: u32) {
        let active = dict! {
            "State" => state,
            "Type" => "802-11-wireless",
            "Id" => "Home",
            "Uuid" => "/profile/1",
            "Devices" => vec![path(WLAN)],
            "SpecificObject" => path(radio),
        };
        model.add(
            "/active/1".to_owned(),
            Interfaces::from([(nm::ACTIVE.to_owned(), active)]),
        );
        model.add(
            nm::MANAGER_PATH.to_owned(),
            Interfaces::from([(
                nm::MANAGER.to_owned(),
                dict! { "PrimaryConnection" => path("/active/1") },
            )]),
        );
    }

    #[test]
    fn groups_by_name_strongest_first() {
        let model = model(&[
            (b"Home", 40, 0x100),
            (b"Cafe", 60, 0),
            (b"Home", 80, 0x400),
            (b"", 99, 0),
            (b"\0\0", 99, 0),
        ]);
        let networks = model.snapshot().access_points;
        let shown: Vec<_> = networks
            .iter()
            .map(|network| {
                let security = network.security.name();
                (network.ssid.as_str(), network.strength, security)
            })
            .collect();
        assert_eq!(shown, [("Home", 80, "wpa3"), ("Cafe", 60, "none")]);
        assert_eq!(networks[0].frequency, 2414);
    }

    #[test]
    fn believes_connectivity_only_when_checked() {
        let connectivity = |code: u32, available: bool, enabled: bool| {
            let mut model = Model::default();
            let properties = dict! {
                "Connectivity" => code,
                "ConnectivityCheckAvailable" => available,
                "ConnectivityCheckEnabled" => enabled,
            };
            model.add(
                nm::MANAGER_PATH.to_owned(),
                Interfaces::from([(nm::MANAGER.to_owned(), properties)]),
            );
            model.snapshot().connectivity
        };
        assert_eq!(connectivity(4, true, true), "full");
        assert_eq!(connectivity(4, false, true), "unknown");
        assert_eq!(connectivity(4, true, false), "unknown");
        assert_eq!(connectivity(1, false, false), "none");
    }

    #[test]
    fn active_follows_the_device_to_another_radio() {
        let mut model = model(&[(b"Home", 40, 0), (b"Cafe", 60, 0)]);
        save(&mut model, "/profile/1", b"Home", 0);
        connect(&mut model, "/ap/0", 1);
        assert!(!model.wifi_target("Home").active);
        connect(&mut model, "/ap/0", ACTIVATED);
        let snapshot = model.snapshot();
        assert_eq!(snapshot.primary_type, "wifi");
        assert_eq!(snapshot.primary_name, "Home");
        assert_eq!(snapshot.primary_strength, 40);
        assert!(!snapshot.access_points[0].active);
        assert!(snapshot.access_points[1].active);
        assert!(snapshot.access_points[1].saved);
        assert_eq!(snapshot.connections[0].device, "wlan0");
        assert!(model.wifi_target("Home").active);

        let roamed = dict! { "ActiveAccessPoint" => path("/ap/1") };
        model.change(WLAN, nm::WIRELESS, roamed, &[]);
        assert_eq!(model.snapshot().primary_strength, 60);
    }

    #[test]
    fn finds_names_that_are_not_text() {
        let mut model = model(&[(b"caf\xe9", 40, 0), ("caf\u{fffd}".as_bytes(), 30, 0)]);
        save(&mut model, "/profile/1", b"caf\xe9", 0);
        assert_eq!(model.snapshot().access_points.len(), 1);
        // The exact name wins over the stronger one that only looks alike.
        let exact = model.wifi_target("caf\u{fffd}");
        assert_eq!(exact.radio.unwrap().path, "/ap/1");
        assert_eq!(exact.profile, None);

        model.change(
            WLAN,
            nm::WIRELESS,
            dict! { "AccessPoints" => vec![path("/ap/0")] },
            &[],
        );
        let lossy = model.wifi_target("caf\u{fffd}");
        assert_eq!(lossy.radio.unwrap().ssid, b"caf\xe9");
        assert_eq!(lossy.profile.as_deref(), Some("/profile/1"));
    }

    /// The security and radio that are shown, which must be the ones to join.
    fn shown(model: &Model) -> (&'static str, String) {
        let networks = model.snapshot().access_points;
        assert_eq!(networks.len(), 1);
        let radio = model.wifi_target("Home").radio.unwrap();
        assert_eq!(radio.security, networks[0].security);
        assert_eq!(radio.strength, networks[0].strength);
        (radio.security.name(), radio.path)
    }

    #[test]
    fn a_strong_open_twin_does_not_hide_a_protected_network() {
        let mut model = model(&[(b"Home", 99, 0), (b"Home", 40, 0x100), (b"Home", 50, 0x100)]);
        assert_eq!(shown(&model), ("wpa", "/ap/2".to_owned()));
        save_with(&mut model, "/profile/1", b"Home", 0, Security::Wpa);
        assert_eq!(shown(&model), ("wpa", "/ap/2".to_owned()));
        assert_eq!(model.wifi_target("Home").mismatch, None);
        // Only the twin is in range.
        model.change("/ap/1", nm::ACCESS_POINT, dict! { "RsnFlags" => 0u32 }, &[]);
        model.change("/ap/2", nm::ACCESS_POINT, dict! { "RsnFlags" => 0u32 }, &[]);
        assert_eq!(model.wifi_target("Home").mismatch, Some(Security::Wpa));
    }

    #[test]
    fn enterprise_goes_before_open_but_not_before_a_password() {
        let open = model(&[(b"Home", 90, 0), (b"Home", 20, 0x200)]);
        assert_eq!(shown(&open), ("enterprise", "/ap/1".to_owned()));
        let password = model(&[(b"Home", 90, 0x200), (b"Home", 20, 0x100)]);
        assert_eq!(shown(&password), ("wpa", "/ap/1".to_owned()));
    }

    #[test]
    fn the_saved_security_decides() {
        let mut model = model(&[(b"Home", 90, 0x400), (b"Home", 20, 0x100)]);
        assert_eq!(shown(&model).0, "wpa3");
        save_with(&mut model, "/profile/1", b"Home", 9, Security::Wpa);
        assert_eq!(shown(&model), ("wpa", "/ap/1".to_owned()));
        // A radio with WPA2 and WPA3 suits a profile for WPA3 too.
        model.remove("/profile/1", &[nm::PROFILE.to_owned()]);
        save_with(&mut model, "/profile/2", b"Home", 0, Security::Wpa3);
        let both = dict! { "RsnFlags" => 0x500u32, "Strength" => 95u8 };
        model.change("/ap/1", nm::ACCESS_POINT, both, &[]);
        assert_eq!(shown(&model), ("wpa", "/ap/1".to_owned()));
        assert_eq!(model.wifi_target("Home").mismatch, None);
    }

    #[test]
    fn prefers_the_profile_that_was_used_last() {
        let mut model = model(&[(b"Home", 40, 0)]);
        save(&mut model, "/profile/1", b"Home", 20);
        save(&mut model, "/profile/2", b"Home", 10);
        let target = model.wifi_target("Home");
        assert_eq!(target.profile.as_deref(), Some("/profile/1"));
        model.remove("/profile/1", &[nm::PROFILE.to_owned()]);
        let target = model.wifi_target("Home");
        assert_eq!(target.profile.as_deref(), Some("/profile/2"));
    }

    #[test]
    fn hides_profiles_of_other_programs() {
        let mut model = model(&[]);
        save(&mut model, "/profile/1", b"Home", 0);
        assert_eq!(model.snapshot().connections.len(), 1);
        model.change("/profile/1", nm::PROFILE, dict! { "Flags" => 0x2u32 }, &[]);
        assert!(model.snapshot().connections.is_empty());
    }

    #[test]
    fn tells_strength_from_other_changes() {
        let mut model = model(&[(b"Home", 40, 0), (b"Cafe", 60, 0)]);
        let old = model.snapshot();
        assert!(!old.differs_only_in_strength(&old));
        model.change("/ap/0", nm::ACCESS_POINT, dict! { "Strength" => 90u8 }, &[]);
        let stronger = model.snapshot();
        assert!(stronger.differs_only_in_strength(&old));
        assert_eq!(stronger.changes(&old).len(), 1);
        save(&mut model, "/profile/1", b"Home", 0);
        assert!(!model.snapshot().differs_only_in_strength(&old));
    }

    #[test]
    fn a_late_profile_does_not_come_back() {
        let mut model = model(&[]);
        model.set_profile("/gone".into(), Profile::from_settings(&Settings::new()));
        assert!(model.snapshot().connections.is_empty());
    }

    #[test]
    fn an_absent_autoconnect_is_on() {
        let settings = Settings::from([("connection".to_owned(), dict! { "id" => "Home" })]);
        assert!(Profile::from_settings(&settings).autoconnect);
        let settings =
            Settings::from([("connection".to_owned(), dict! { "autoconnect" => false })]);
        assert!(!Profile::from_settings(&settings).autoconnect);
    }
}
