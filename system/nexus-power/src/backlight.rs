//! Finds and reads the backlight of the built-in display in sysfs.

use std::fs;
use std::path::Path;

use nexus_core::{Error, Result};

pub const ROOT: &str = "/sys/class/backlight";

/// The lowest level that this program writes is this part of the maximum. On
/// many panels level 0 switches the light off, which leaves a black screen, and
/// the kernel does not tell which ones do.
const LOWEST: f64 = 0.01;

#[derive(Clone, Debug, PartialEq)]
pub struct Backlight {
    pub name: String,
    max: u32,
    level: u32,
}

impl Backlight {
    /// The best device below `root`, or `None`.
    pub fn find(root: &Path) -> Option<Self> {
        fs::read_dir(root)
            .ok()?
            .filter_map(|entry| {
                let entry = entry.ok()?;
                let name = entry.file_name().into_string().ok()?;
                let path = entry.path();
                let backlight = Self {
                    max: number(&path.join("max_brightness")).filter(|max| *max > 0)?,
                    // Not `actual_brightness`: some drivers round it or use
                    // another scale there, and it asks the hardware.
                    level: number(&path.join("brightness"))?,
                    name,
                };
                Some((rank(&path), backlight))
            })
            .min_by(|(a, first), (b, second)| (a, &first.name).cmp(&(b, &second.name)))
            .map(|(_, backlight)| backlight)
    }

    /// 0 to 1, as it is, even if another program chose less than [`LOWEST`].
    pub fn fraction(&self) -> f64 {
        f64::from(self.level.min(self.max)) / f64::from(self.max)
    }

    /// The level to write for a fraction. Never 0.
    pub fn level_for(&self, fraction: f64) -> Result<u32> {
        if !(0.0..=1.0).contains(&fraction) {
            return Err(Error::InvalidArgument(
                "the brightness must be from 0 to 1".into(),
            ));
        }
        let max = f64::from(self.max);
        let level = (fraction * max).round().max((LOWEST * max).ceil());
        // In range: 1 <= level <= max, because max is at least 1.
        Ok(level as u32)
    }
}

fn number(path: &Path) -> Option<u32> {
    fs::read_to_string(path).ok()?.trim().parse().ok()
}

/// Lower is better. The kernel documentation recommends this order of types.
/// With two graphics cards, both can have a raw device, and only the one whose
/// connector is on belongs to the panel.
fn rank(path: &Path) -> (u8, bool) {
    let text = |name| fs::read_to_string(path.join(name)).unwrap_or_default();
    let kind = match text("type").trim() {
        "firmware" => 0,
        "platform" => 1,
        "raw" => 2,
        _ => 3,
    };
    (kind, text("device/enabled").trim() != "enabled")
}

#[cfg(test)]
mod tests {
    use super::*;

    fn add(root: &Path, name: &str, kind: &str, max: &str, level: &str) {
        let path = root.join(name);
        fs::create_dir_all(path.join("device")).unwrap();
        for (file, text) in [
            ("type", kind),
            ("max_brightness", max),
            ("brightness", level),
        ] {
            fs::write(path.join(file), format!("{text}\n")).unwrap();
        }
    }

    fn found(root: &Path) -> Option<String> {
        Backlight::find(root).map(|backlight| backlight.name)
    }

    #[test]
    fn prefers_firmware_then_platform_then_raw() {
        let root = tempfile::tempdir().unwrap();
        assert_eq!(found(root.path()), None);
        assert_eq!(found(&root.path().join("missing")), None);
        for (name, kind) in [("a", "raw"), ("b", "platform"), ("c", "firmware")] {
            add(root.path(), name, kind, "100", "50");
            assert_eq!(found(root.path()).as_deref(), Some(name));
        }
    }

    #[test]
    fn prefers_the_panel_that_is_on() {
        let root = tempfile::tempdir().unwrap();
        add(root.path(), "amdgpu_bl1", "raw", "255", "9");
        add(root.path(), "nvidia_0", "raw", "100", "9");
        assert_eq!(found(root.path()).as_deref(), Some("amdgpu_bl1"));
        fs::write(root.path().join("nvidia_0/device/enabled"), "enabled\n").unwrap();
        assert_eq!(found(root.path()).as_deref(), Some("nvidia_0"));
    }

    #[test]
    fn ignores_broken_devices() {
        let root = tempfile::tempdir().unwrap();
        add(root.path(), "zero", "firmware", "0", "0");
        add(root.path(), "text", "firmware", "many", "0");
        fs::create_dir(root.path().join("empty")).unwrap();
        assert_eq!(found(root.path()), None);
    }

    #[test]
    fn never_writes_zero() {
        for (max, lowest) in [(1, 1), (7, 1), (100, 1), (255, 3), (120_000, 1200)] {
            let backlight = Backlight {
                name: "x".into(),
                max,
                level: 0,
            };
            assert_eq!(backlight.level_for(0.0), Ok(lowest));
            assert_eq!(backlight.level_for(1.0), Ok(max));
        }
    }

    #[test]
    fn converts_both_ways() {
        let mut backlight = Backlight {
            name: "x".into(),
            max: 255,
            level: 0,
        };
        assert_eq!(backlight.fraction(), 0.0);
        for level in 3..=255 {
            backlight.level = level;
            assert_eq!(backlight.level_for(backlight.fraction()), Ok(level));
        }
        for wrong in [-0.1, 1.1, f64::NAN, f64::INFINITY] {
            assert!(matches!(
                backlight.level_for(wrong),
                Err(Error::InvalidArgument(_))
            ));
        }
    }
}
