//! The devices of this computer, from sysfs.

use std::collections::{BTreeMap, HashSet};
use std::fs;
use std::path::{Path, PathBuf};

use nexus_core::{Dict, dict};

use crate::names::{PciId, PciNames};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Class {
    Gpu,
    Network,
    Audio,
    Storage,
    UsbController,
    Other,
}

impl Class {
    fn as_str(self) -> &'static str {
        match self {
            Self::Gpu => "gpu",
            Self::Network => "network",
            Self::Audio => "audio",
            Self::Storage => "storage",
            Self::UsbController => "usb-controller",
            Self::Other => "other",
        }
    }
}

#[derive(Clone, Debug, PartialEq)]
pub struct Device {
    pub id: String,
    /// `None` while neither the bus nor the kernel told what it does.
    pub class: Option<Class>,
    pub vendor: String,
    pub model: String,
    pub driver: String,
    pub bus: String,
}

impl Device {
    pub fn to_dict(&self) -> Dict {
        dict! {
            "id" => self.id.as_str(),
            "class" => self.class.unwrap_or(Class::Other).as_str(),
            "vendor" => self.vendor.as_str(),
            "model" => self.model.as_str(),
            "driver" => self.driver.as_str(),
            "bus" => self.bus.as_str(),
        }
    }
}

/// Reads all PCI and USB devices, and those on other buses that the kernel
/// uses as graphics, network, sound or storage device. Sorted by ID.
pub fn read(sys: &Path, pci_ids: &Path) -> Vec<Device> {
    // The key is the real directory, so that children are found by path.
    let mut devices = BTreeMap::new();
    read_pci(sys, pci_ids, &mut devices);
    read_usb(sys, &mut devices);
    read_kernel_classes(sys, &mut devices);
    let mut devices: Vec<_> = devices.into_values().collect();
    devices.sort_by(|a, b| a.id.cmp(&b.id));
    devices
}

fn read_pci(sys: &Path, pci_ids: &Path, devices: &mut BTreeMap<PathBuf, Device>) {
    let mut found = Vec::new();
    for (name, path) in entries(&sys.join("bus/pci/devices")) {
        let Some(class) = hex(&path, "class") else {
            continue;
        };
        // Bridges only connect other devices.
        if class >> 16 == 0x06 {
            continue;
        }
        let id = (
            hex(&path, "vendor").unwrap_or_default() as u16,
            hex(&path, "device").unwrap_or_default() as u16,
        );
        found.push((name, path, class, id));
    }
    let wanted: HashSet<PciId> = found.iter().map(|(.., id)| *id).collect();
    if wanted.is_empty() {
        return;
    }
    let names = PciNames::load(pci_ids, &wanted);
    for (name, path, class, id) in found {
        let device = Device {
            id: format!("pci:{name}"),
            class: pci_class(class),
            vendor: names.vendor(id),
            model: names.device(id),
            driver: link_name(&path, "driver"),
            bus: "pci".into(),
        };
        devices.insert(path, device);
    }
}

/// Maps the class code, which is 0xBBSSPP: base class, subclass, interface.
fn pci_class(code: u32) -> Option<Class> {
    match code >> 8 {
        // An SD card reader counts as storage.
        0x0100..=0x01ff | 0x0805 => Some(Class::Storage),
        0x0200..=0x02ff => Some(Class::Network),
        0x0300..=0x03ff => Some(Class::Gpu),
        0x0401 | 0x0403 => Some(Class::Audio),
        0x0c03 => Some(Class::UsbController),
        _ => None,
    }
}

fn read_usb(sys: &Path, devices: &mut BTreeMap<PathBuf, Device>) {
    for (name, path) in entries(&sys.join("bus/usb/devices")) {
        // Names with a colon are interfaces, "usb1" is a root hub.
        if name.contains(':') || name.starts_with("usb") {
            continue;
        }
        let Some(class) = bare_hex(&path, "bDeviceClass") else {
            continue;
        };
        const HUB: u32 = 0x09;
        if class == HUB {
            continue;
        }
        let interfaces: Vec<_> = entries(&path)
            .into_iter()
            .filter(|(child, _)| child.starts_with(&format!("{name}:")))
            .collect();
        let classes: Vec<_> = interfaces
            .iter()
            .filter_map(|(_, path)| bare_hex(path, "bInterfaceClass"))
            .collect();
        let driver = interfaces
            .iter()
            .map(|(_, path)| link_name(path, "driver"))
            .find(|driver| !driver.is_empty())
            .unwrap_or_default();
        let text = |file: &str, id: &str| {
            text(&path.join(file)).unwrap_or_else(|| format!("0x{}", text_or_empty(&path.join(id))))
        };
        let device = Device {
            id: format!("usb:{name}"),
            class: usb_class(&classes),
            vendor: text("manufacturer", "idVendor"),
            model: text("product", "idProduct"),
            driver,
            bus: "usb".into(),
        };
        devices.insert(path, device);
    }
}

fn usb_class(interfaces: &[u32]) -> Option<Class> {
    const AUDIO: u32 = 0x01;
    const STORAGE: u32 = 0x08;
    const VIDEO: u32 = 0x0e;
    if interfaces.contains(&VIDEO) {
        // A camera, even with a microphone.
        Some(Class::Other)
    } else if interfaces.contains(&AUDIO) {
        Some(Class::Audio)
    } else if interfaces.contains(&STORAGE) {
        Some(Class::Storage)
    } else {
        None
    }
}

/// Uses what the kernel made of the devices. This tells the purpose of devices
/// with a vendor-specific class, such as USB network adapters, and finds the
/// built-in devices of ARM computers, which are on neither PCI nor USB.
fn read_kernel_classes(sys: &Path, devices: &mut BTreeMap<PathBuf, Device>) {
    let kinds = [
        ("drm", Class::Gpu),
        ("net", Class::Network),
        ("sound", Class::Audio),
        ("block", Class::Storage),
    ];
    for (kind, class) in kinds {
        for (name, path) in entries(&sys.join("class").join(kind)) {
            // "card0-HDMI-A-1" is a connector and "controlC0" part of a card.
            let part = matches!(kind, "drm" | "sound")
                && (!name.starts_with("card") || name.contains('-'));
            if part {
                continue;
            }
            // Virtual devices such as "lo" and "loop0" have no such link.
            let Ok(hardware) = fs::canonicalize(path.join("device")) else {
                continue;
            };
            let owner = hardware
                .ancestors()
                .find(|path| devices.contains_key(*path))
                .map(Path::to_owned);
            if let Some(device) = owner.and_then(|owner| devices.get_mut(&owner)) {
                device.class.get_or_insert(class);
                continue;
            }
            let bus = link_name(&hardware, "subsystem");
            let model = file_name(&hardware);
            let device = Device {
                id: format!("{bus}:{model}"),
                class: Some(class),
                vendor: String::new(),
                model,
                driver: link_name(&hardware, "driver"),
                bus,
            };
            devices.insert(hardware, device);
        }
    }
}

/// The names in a directory with the real paths behind them, sorted by name.
fn entries(directory: &Path) -> Vec<(String, PathBuf)> {
    let Ok(entries) = fs::read_dir(directory) else {
        return Vec::new();
    };
    let mut entries: Vec<_> = entries
        .flatten()
        .filter_map(|entry| {
            // A device can disappear at any time.
            let path = fs::canonicalize(entry.path()).ok()?;
            Some((entry.file_name().to_string_lossy().into_owned(), path))
        })
        .collect();
    entries.sort();
    entries
}

/// The last part of a link's target, for example the name of the driver.
fn link_name(path: &Path, link: &str) -> String {
    fs::read_link(path.join(link))
        .map(|target| file_name(&target))
        .unwrap_or_default()
}

fn file_name(path: &Path) -> String {
    path.file_name()
        .map(|name| name.to_string_lossy().into_owned())
        .unwrap_or_default()
}

/// The trimmed content of a file, or `None` if it is missing or empty.
pub fn text(path: &Path) -> Option<String> {
    let bytes = fs::read(path).ok()?;
    let text = String::from_utf8_lossy(&bytes);
    let text = text.trim_matches(|c: char| c.is_whitespace() || c == '\0');
    (!text.is_empty()).then(|| text.to_owned())
}

pub fn text_or_empty(path: &Path) -> String {
    text(path).unwrap_or_default()
}

/// A number written as `0x8086`, as PCI does.
pub fn hex(directory: &Path, file: &str) -> Option<u32> {
    u32::from_str_radix(text(&directory.join(file))?.strip_prefix("0x")?, 16).ok()
}

/// A number written as `1d6b`, as USB does.
fn bare_hex(directory: &Path, file: &str) -> Option<u32> {
    u32::from_str_radix(&text(&directory.join(file))?, 16).ok()
}
