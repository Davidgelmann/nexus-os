//! Finds the graphics processors and says how to draw on one of them.

use std::fs;
use std::path::Path;

use crate::files;

const NVIDIA: u32 = 0x10de;
const INTEL: u32 = 0x8086;

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub enum Choice {
    #[default]
    Auto,
    Discrete,
    Integrated,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Gpu {
    /// PCI address, such as `0000:01:00.0`.
    pub address: String,
    pub vendor: u32,
    pub driver: String,
    pub discrete: bool,
    /// The firmware showed its messages here, so programs use it by default.
    pub primary: bool,
    memory: u64,
}

/// Reads the devices with a driver that can draw. `devices` is
/// `/sys/bus/pci/devices` except in tests.
pub fn find(devices: &Path) -> Vec<Gpu> {
    let mut found: Vec<Gpu> = fs::read_dir(devices)
        .into_iter()
        .flatten()
        .flatten()
        .filter_map(|entry| read(&entry.path()))
        .collect();
    found.sort_by(|a, b| a.address.cmp(&b.address));
    found
}

fn read(device: &Path) -> Option<Gpu> {
    let number = |name: &str| {
        let text = files::read(&device.join(name))?;
        u32::from_str_radix(text.trim_start_matches("0x"), 16).ok()
    };
    // Class 0x03 is a display controller.
    if number("class")? >> 16 != 0x03 {
        return None;
    }
    let driver = fs::read_link(device.join("driver")).ok()?;
    let driver = driver.file_name()?.to_str()?.to_owned();
    // A processor for a virtual machine has the driver vfio-pci.
    if !["nvidia", "nouveau", "amdgpu", "radeon", "i915", "xe"].contains(&driver.as_str()) {
        return None;
    }
    let address = device.file_name()?.to_str()?.to_owned();
    let vendor = number("vendor")?;
    Some(Gpu {
        discrete: match vendor {
            NVIDIA => true,
            // Intel's integrated processors are always on the first bus.
            INTEL => !address.starts_with("0000:00:"),
            _ => !has_northbridge_sensor(device),
        },
        primary: number("boot_vga") == Some(1),
        memory: files::read(&device.join("mem_info_vram_total"))
            .and_then(|bytes| bytes.parse().ok())
            .unwrap_or(0),
        address,
        vendor,
        driver,
    })
}

/// amdgpu shows the voltage of the northbridge for integrated processors only.
fn has_northbridge_sensor(device: &Path) -> bool {
    fs::read_dir(device.join("hwmon"))
        .into_iter()
        .flatten()
        .flatten()
        .any(|sensor| sensor.path().join("in1_input").exists())
}

/// The variables that make OpenGL and Vulkan use the chosen processor. Empty if
/// the default is right. An error is a message for the person.
pub fn environment(
    gpus: &[Gpu],
    choice: Choice,
) -> Result<Vec<(&'static str, String)>, &'static str> {
    let chosen = match choice {
        // The memory decides if a sensor is missing and both look discrete.
        Choice::Auto | Choice::Discrete => gpus
            .iter()
            .filter(|gpu| gpu.discrete)
            .max_by_key(|gpu| (gpu.vendor == NVIDIA, gpu.memory)),
        Choice::Integrated => gpus.iter().find(|gpu| !gpu.discrete),
    };
    let Some(chosen) = chosen else {
        return match choice {
            Choice::Auto => Ok(Vec::new()),
            Choice::Discrete => Err("No discrete graphics processor found."),
            Choice::Integrated => Err("No integrated graphics processor found."),
        };
    };
    if gpus.len() < 2 || (choice == Choice::Auto && chosen.primary) {
        return Ok(Vec::new());
    }
    if chosen.driver == "nvidia" {
        return Ok(vec![
            ("__NV_PRIME_RENDER_OFFLOAD", "1".to_owned()),
            ("__GLX_VENDOR_LIBRARY_NAME", "nvidia".to_owned()),
            ("__VK_LAYER_NV_optimus", "NVIDIA_only".to_owned()),
        ]);
    }
    // DRI_PRIME=1 means "not the default one", which is wrong if the screen is
    // connected to the chosen processor. The address always fits.
    let address = chosen.address.replace([':', '.'], "_");
    let mut variables = vec![("DRI_PRIME", format!("pci-{address}"))];
    if gpus.iter().any(|gpu| gpu.driver == "nvidia") {
        variables.push(("__GLX_VENDOR_LIBRARY_NAME", "mesa".to_owned()));
        variables.push(("__VK_LAYER_NV_optimus", "non_NVIDIA_only".to_owned()));
    }
    Ok(variables)
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::os::unix::fs::symlink;

    struct Device<'a> {
        address: &'a str,
        class: &'a str,
        vendor: &'a str,
        driver: &'a str,
        primary: bool,
        northbridge: bool,
    }

    const INTEGRATED: Device = Device {
        address: "0000:00:02.0",
        class: "0x030000",
        vendor: "0x8086",
        driver: "i915",
        primary: true,
        northbridge: false,
    };
    const GEFORCE: Device = Device {
        address: "0000:01:00.0",
        class: "0x030200",
        vendor: "0x10de",
        driver: "nvidia",
        primary: false,
        northbridge: false,
    };
    const RADEON: Device = Device {
        address: "0000:03:00.0",
        vendor: "0x1002",
        driver: "amdgpu",
        ..GEFORCE
    };
    const RYZEN: Device = Device {
        address: "0000:c4:00.0",
        class: "0x030000",
        primary: true,
        northbridge: true,
        ..RADEON
    };

    fn computer(devices: &[Device]) -> Vec<Gpu> {
        let root = tempfile::tempdir().unwrap();
        for device in devices {
            let folder = root.path().join(device.address);
            fs::create_dir_all(folder.join("hwmon/hwmon3")).unwrap();
            fs::write(folder.join("class"), device.class).unwrap();
            fs::write(folder.join("vendor"), device.vendor).unwrap();
            fs::write(
                folder.join("boot_vga"),
                if device.primary { "1\n" } else { "0\n" },
            )
            .unwrap();
            symlink(
                format!("../../drivers/{}", device.driver),
                folder.join("driver"),
            )
            .unwrap();
            if device.northbridge {
                fs::write(folder.join("hwmon/hwmon3/in1_input"), "800\n").unwrap();
            }
        }
        find(root.path())
    }

    fn names(variables: &[(&'static str, String)]) -> Vec<String> {
        variables
            .iter()
            .map(|(name, value)| format!("{name}={value}"))
            .collect()
    }

    #[test]
    fn a_laptop_with_nvidia_offloads() {
        let gpus = computer(&[INTEGRATED, GEFORCE]);
        let expected = [
            "__NV_PRIME_RENDER_OFFLOAD=1",
            "__GLX_VENDOR_LIBRARY_NAME=nvidia",
            "__VK_LAYER_NV_optimus=NVIDIA_only",
        ];
        assert_eq!(names(&environment(&gpus, Choice::Auto).unwrap()), expected);
        assert_eq!(
            names(&environment(&gpus, Choice::Discrete).unwrap()),
            expected
        );
        assert_eq!(
            names(&environment(&gpus, Choice::Integrated).unwrap()),
            [
                "DRI_PRIME=pci-0000_00_02_0",
                "__GLX_VENDOR_LIBRARY_NAME=mesa",
                "__VK_LAYER_NV_optimus=non_NVIDIA_only"
            ]
        );
    }

    #[test]
    fn a_laptop_with_two_amd_processors_uses_the_address() {
        let gpus = computer(&[RADEON, RYZEN]);
        assert_eq!(
            names(&environment(&gpus, Choice::Auto).unwrap()),
            ["DRI_PRIME=pci-0000_03_00_0"]
        );
        assert_eq!(
            names(&environment(&gpus, Choice::Integrated).unwrap()),
            ["DRI_PRIME=pci-0000_c4_00_0"]
        );
    }

    #[test]
    fn nouveau_is_a_mesa_driver() {
        let gpus = computer(&[
            INTEGRATED,
            Device {
                driver: "nouveau",
                ..GEFORCE
            },
        ]);
        assert_eq!(
            names(&environment(&gpus, Choice::Auto).unwrap()),
            ["DRI_PRIME=pci-0000_01_00_0"]
        );
    }

    #[test]
    fn a_desktop_whose_screen_is_on_the_discrete_one_needs_nothing() {
        let gpus = computer(&[
            Device {
                primary: false,
                ..INTEGRATED
            },
            Device {
                primary: true,
                ..GEFORCE
            },
        ]);
        assert!(environment(&gpus, Choice::Auto).unwrap().is_empty());
    }

    #[test]
    fn one_processor_needs_nothing_and_a_missing_one_is_told() {
        let gpus = computer(&[RYZEN]);
        assert!(environment(&gpus, Choice::Auto).unwrap().is_empty());
        assert!(environment(&gpus, Choice::Integrated).unwrap().is_empty());
        assert!(environment(&gpus, Choice::Discrete).is_err());
        assert!(environment(&[], Choice::Auto).unwrap().is_empty());
    }

    #[test]
    fn other_devices_and_processors_of_virtual_machines_are_left_out() {
        let gpus = computer(&[
            INTEGRATED,
            Device {
                driver: "vfio-pci",
                ..GEFORCE
            },
            Device {
                class: "0x040300",
                address: "0000:01:00.1",
                ..GEFORCE
            },
        ]);
        assert_eq!(gpus.len(), 1);
    }
}
