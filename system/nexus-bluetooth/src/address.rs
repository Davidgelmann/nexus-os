//! Bluetooth device addresses.

use std::fmt;

use nexus_core::{Error, Result};

/// A device address such as `AA:BB:CC:DD:EE:FF`, always in upper case.
#[derive(Clone, Debug, PartialEq, Eq, Hash, PartialOrd, Ord)]
pub struct Address(String);

impl Address {
    /// Reads an address from a client.
    pub fn parse(text: &str) -> Result<Self> {
        Self::read(text, ':').ok_or_else(|| {
            Error::InvalidArgument("the address must look like AA:BB:CC:DD:EE:FF".into())
        })
    }

    /// Reads the address from a BlueZ device path, which ends in
    /// `/dev_AA_BB_CC_DD_EE_FF`.
    pub fn from_path(path: &str) -> Option<Self> {
        let (adapter, device) = path.rsplit_once('/')?;
        if !adapter.starts_with("/org/bluez/") {
            return None;
        }
        Self::read(device.strip_prefix("dev_")?, '_')
    }

    fn read(text: &str, separator: char) -> Option<Self> {
        let mut parts = 0;
        for part in text.split(separator) {
            if part.len() != 2 || !part.bytes().all(|byte| byte.is_ascii_hexdigit()) {
                return None;
            }
            parts += 1;
        }
        (parts == 6).then(|| Self(text.replace(separator, ":").to_ascii_uppercase()))
    }

    pub fn as_str(&self) -> &str {
        &self.0
    }
}

impl fmt::Display for Address {
    fn fmt(&self, formatter: &mut fmt::Formatter<'_>) -> fmt::Result {
        formatter.write_str(&self.0)
    }
}

/// A device with the address under which clients hear about it.
///
/// Only the path stays the same: a device with a private address gets its real
/// one while it is being paired (`device_update_addr` in BlueZ).
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Peer {
    pub path: String,
    pub address: Address,
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn accepts_addresses_in_any_case() {
        let address = Address::parse("aa:bb:cc:00:11:fF").unwrap();
        assert_eq!(address.as_str(), "AA:BB:CC:00:11:FF");
    }

    #[test]
    fn refuses_everything_else() {
        for text in [
            "",
            "AA:BB:CC:DD:EE",
            "AA:BB:CC:DD:EE:FF:00",
            "AA:BB:CC:DD:EE:FG",
            "AA-BB-CC-DD-EE-FF",
            "AA:BB:CC:DD:EE:FF ",
            "AABB:CC:DD:EE:F:F",
            "+A:BB:CC:DD:EE:FF",
            "éA:BB:CC:DD:EE:FF",
            "../../org/bluez",
        ] {
            assert!(
                matches!(Address::parse(text), Err(Error::InvalidArgument(_))),
                "{text}"
            );
        }
    }

    #[test]
    fn reads_device_paths() {
        let address = Address::from_path("/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF").unwrap();
        assert_eq!(address.as_str(), "AA:BB:CC:DD:EE:FF");
        assert_eq!(Address::from_path("/org/bluez/hci0"), None);
        assert_eq!(Address::from_path("/x/hci0/dev_AA_BB_CC_DD_EE_FF"), None);
        assert_eq!(
            Address::from_path("/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF/sep1"),
            None
        );
    }
}
