//! The graphics processors that Vulkan offers, from `vulkaninfo --summary`.

use std::fmt;
use std::path::Path;
use std::time::Duration;

use nexus_core::{Error, Result, process};

/// A broken driver can hang. Usually the tool takes less than a second.
const LIMIT: Duration = Duration::from_secs(20);

/// The parts are compared from left to right.
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
pub struct Version(pub u32, pub u32, pub u32);

impl fmt::Display for Version {
    fn fmt(&self, formatter: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(formatter, "{}.{}.{}", self.0, self.1, self.2)
    }
}

impl Version {
    fn parse(text: &str) -> Option<Self> {
        let mut parts = text.split('.').map(|part| part.parse().ok());
        Some(Self(parts.next()??, parts.next()??, parts.next()??))
    }
}

#[derive(Clone, Debug, PartialEq)]
pub struct Device {
    pub version: Version,
    /// The PCI IDs of vendor and device.
    pub id: (u32, u32),
    /// The processor draws, as Mesa's llvmpipe does.
    pub software: bool,
    /// The version of the driver, such as `26.2.4-1ubuntu1` or `580.95.05`.
    pub driver_version: String,
}

/// Runs the tool. Without any Vulkan driver the list is empty.
pub async fn devices(tool: &Path) -> Result<Vec<Device>> {
    let output = process::output(tool, &["--summary"], LIMIT).await?;
    let text = String::from_utf8_lossy(&output.stdout);
    if output.status.success() {
        return Ok(parse(&text));
    }
    let errors = String::from_utf8_lossy(&output.stderr);
    if text.contains("ERROR_INCOMPATIBLE_DRIVER") || errors.contains("ERROR_INCOMPATIBLE_DRIVER") {
        return Ok(Vec::new());
    }
    let reason = errors.lines().last().unwrap_or_default().trim();
    Err(Error::Failed(format!(
        "{} failed ({}): {reason}",
        tool.display(),
        output.status
    )))
}

/// Reads the blocks after `Devices:`. Each starts with `GPU0:` and has lines
/// such as `apiVersion = 1.4.354`.
fn parse(summary: &str) -> Vec<Device> {
    let mut blocks: Vec<Vec<(&str, &str)>> = Vec::new();
    for line in summary.lines().skip_while(|line| *line != "Devices:") {
        let block_starts = line
            .strip_prefix("GPU")
            .and_then(|line| line.strip_suffix(':'))
            .is_some_and(|number| number.parse::<u32>().is_ok());
        if block_starts {
            blocks.push(Vec::new());
        } else if let (Some(block), Some((key, value))) = (blocks.last_mut(), line.split_once('='))
        {
            block.push((key.trim(), value.trim()));
        }
    }
    blocks
        .iter()
        .filter_map(|block| {
            let device = device(block);
            if device.is_none() {
                tracing::warn!(?block, "vulkaninfo describes a device in an unknown way");
            }
            device
        })
        .collect()
}

fn device(block: &[(&str, &str)]) -> Option<Device> {
    let get = |wanted| {
        block
            .iter()
            .find(|(key, _)| *key == wanted)
            .map(|(_, value)| *value)
    };
    let id = |key| u32::from_str_radix(get(key)?.strip_prefix("0x")?, 16).ok();
    let driver_version = get("driverInfo")
        .into_iter()
        .flat_map(str::split_whitespace)
        .find(|word| word.starts_with(|first: char| first.is_ascii_digit()))
        .unwrap_or_default();
    Some(Device {
        version: Version::parse(get("apiVersion")?)?,
        id: (id("vendorID")?, id("deviceID")?),
        software: get("deviceType")? == "PHYSICAL_DEVICE_TYPE_CPU",
        driver_version: driver_version.to_owned(),
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    const LAVAPIPE: &str = include_str!("../tests/data/vulkaninfo-lavapipe.txt");

    #[test]
    fn reads_the_recorded_output() {
        assert_eq!(
            parse(LAVAPIPE),
            [Device {
                version: Version(1, 4, 354),
                id: (0x10005, 0),
                software: true,
                driver_version: "26.2.4-1ubuntu1~26.04.1".into(),
            }]
        );
    }

    #[test]
    fn reads_several_devices() {
        let nvidia = LAVAPIPE
            .replace("GPU0:", "GPU1:")
            .replace("0x10005", "0x10de")
            .replace("0x0000", "0x2684")
            .replace("TYPE_CPU", "TYPE_DISCRETE_GPU");
        let (_, block) = nvidia.split_once("========\nGPU1").unwrap();
        let devices = parse(&format!("{LAVAPIPE}GPU1{block}"));
        assert_eq!(devices.len(), 2);
        assert!(!devices[1].software);
        assert_eq!(devices[1].id, (0x10de, 0x2684));
    }

    #[test]
    fn skips_what_it_does_not_know() {
        assert!(parse("").is_empty());
        assert!(parse("Devices:\n========\nGPU0:\n\tapiVersion = new\n").is_empty());
    }

    #[test]
    fn compares_versions() {
        assert!(Version(1, 3, 290) < Version(1, 4, 0));
        assert_eq!(Version::parse("1.4.354"), Some(Version(1, 4, 354)));
        assert_eq!(Version::parse("1.4"), None);
    }
}
