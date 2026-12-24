//! Names from the `pci.ids` database.

use std::collections::{HashMap, HashSet};
use std::io::{BufRead, BufReader};
use std::path::Path;

/// Vendor and device ID of a PCI device.
pub type PciId = (u16, u16);

/// The names of the devices in this computer. The whole database would take
/// more than a megabyte of memory.
#[derive(Debug, Default)]
pub struct PciNames {
    vendors: HashMap<u16, String>,
    devices: HashMap<PciId, String>,
}

impl PciNames {
    /// Reads the names of `wanted`. Without a database every name is missing.
    pub fn load(path: &Path, wanted: &HashSet<PciId>) -> Self {
        let file = match std::fs::File::open(path) {
            Ok(file) => file,
            Err(error) => {
                tracing::warn!(path = %path.display(), %error, "no PCI names, showing IDs");
                return Self::default();
            }
        };
        Self::parse(BufReader::new(file), wanted)
    }

    /// The format is `vvvv  Vendor`, then `<tab>dddd  Device` for each device
    /// of that vendor. Lines with two tabs are subsystems. The device classes
    /// at the end start with `C`.
    fn parse(mut reader: impl BufRead, wanted: &HashSet<PciId>) -> Self {
        let mut names = Self::default();
        let mut vendor = None;
        let mut line = Vec::new();
        loop {
            line.clear();
            match reader.read_until(b'\n', &mut line) {
                Ok(0) => break,
                Ok(_) => {}
                Err(error) => {
                    tracing::warn!(%error, "cannot read the PCI names completely");
                    break;
                }
            }
            let text = String::from_utf8_lossy(&line);
            let text = text.trim_end();
            if text.is_empty() || text.starts_with('#') || text.starts_with("\t\t") {
                continue;
            }
            if let Some(device) = text.strip_prefix('\t') {
                if let (Some(vendor), Some((id, name))) = (vendor, entry(device))
                    && wanted.contains(&(vendor, id))
                {
                    names.devices.insert((vendor, id), name.to_owned());
                }
                continue;
            }
            // A line that is no vendor starts the class list.
            let Some((id, name)) = entry(text) else {
                vendor = None;
                continue;
            };
            vendor = Some(id);
            if wanted.iter().any(|(wanted, _)| *wanted == id) {
                names.vendors.insert(id, name.to_owned());
            }
        }
        names
    }

    /// The vendor's name, or its ID as `0x8086`.
    pub fn vendor(&self, id: PciId) -> String {
        named(self.vendors.get(&id.0), id.0)
    }

    /// The device's name, or its ID as `0x15f3`.
    pub fn device(&self, id: PciId) -> String {
        named(self.devices.get(&id), id.1)
    }
}

fn named(name: Option<&String>, id: u16) -> String {
    name.cloned().unwrap_or_else(|| format!("{id:#06x}"))
}

fn entry(line: &str) -> Option<(u16, &str)> {
    let (id, name) = line.split_once("  ")?;
    if id.len() != 4 {
        return None;
    }
    Some((u16::from_str_radix(id, 16).ok()?, name.trim()))
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Lines from pci.ids 2026.02.12.
    const DATABASE: &str = "# comment\n\n\
        10de  NVIDIA Corporation\n\
        \t2684  AD102 [GeForce RTX 4090]\n\
        \t\t1043 889d  a subsystem\n\
        8086  Intel Corporation\n\
        \t2684  another device\n\
        C 03  Display controller\n\
        \t00  VGA compatible controller\n";

    #[test]
    fn finds_vendor_and_device() {
        let wanted = HashSet::from([(0x10de, 0x2684)]);
        let names = PciNames::parse(DATABASE.as_bytes(), &wanted);
        assert_eq!(names.vendor((0x10de, 0x2684)), "NVIDIA Corporation");
        assert_eq!(names.device((0x10de, 0x2684)), "AD102 [GeForce RTX 4090]");
        assert_eq!(names.vendors.len(), 1);
        assert_eq!(names.devices.len(), 1);
    }

    #[test]
    fn shows_ids_without_a_name() {
        let names = PciNames::load(Path::new("/nonexistent"), &HashSet::new());
        assert_eq!(names.vendor((0x1af4, 0x1041)), "0x1af4");
        assert_eq!(names.device((0x1af4, 0x0041)), "0x0041");
    }
}
