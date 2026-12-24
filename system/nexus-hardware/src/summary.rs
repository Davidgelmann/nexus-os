//! The description of the whole computer.

use std::collections::HashMap;
use std::path::Path;

use nexus_core::{Dict, dict};
use zbus::proxy::CacheProperties;

use crate::devices::{text, text_or_empty};

/// systemd's hostname service. It also describes the computer, and improves
/// what the firmware says with systemd's hardware database.
#[zbus::proxy(
    interface = "org.freedesktop.hostname1",
    default_service = "org.freedesktop.hostname1",
    default_path = "/org/freedesktop/hostname1"
)]
pub trait Hostname {
    #[zbus(property)]
    fn hostname(&self) -> zbus::Result<String>;
    #[zbus(property)]
    fn chassis(&self) -> zbus::Result<String>;
    #[zbus(property)]
    fn hardware_vendor(&self) -> zbus::Result<String>;
    #[zbus(property)]
    fn hardware_model(&self) -> zbus::Result<String>;
    #[zbus(property)]
    fn firmware_version(&self) -> zbus::Result<String>;
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Summary {
    pub hostname: String,
    pub vendor: String,
    pub model: String,
    pub chassis: String,
    pub firmware_version: String,
    pub cpu_model: String,
    pub cpu_threads: u32,
    pub memory_bytes: u64,
    pub architecture: String,
    pub kernel: String,
    pub virtualization: String,
}

impl Summary {
    pub fn to_dict(&self) -> Dict {
        dict! {
            "hostname" => self.hostname.as_str(),
            "vendor" => self.vendor.as_str(),
            "model" => self.model.as_str(),
            "chassis" => self.chassis.as_str(),
            "firmwareVersion" => self.firmware_version.as_str(),
            "cpuModel" => self.cpu_model.as_str(),
            "cpuThreads" => self.cpu_threads,
            "memoryBytes" => self.memory_bytes,
            "architecture" => self.architecture.as_str(),
            "kernel" => self.kernel.as_str(),
            "virtualization" => self.virtualization.as_str(),
        }
    }

    /// What the kernel tells, without any service.
    pub fn read(sys: &Path, proc: &Path) -> Self {
        let dmi = sys.join("class/dmi/id");
        let cpu = std::fs::read_to_string(proc.join("cpuinfo")).unwrap_or_default();
        let memory = std::fs::read_to_string(proc.join("meminfo")).unwrap_or_default();
        let kernel = proc.join("sys/kernel");
        Self {
            hostname: text_or_empty(&kernel.join("hostname")),
            vendor: real(text(&dmi.join("sys_vendor"))),
            // ARM computers have a device tree instead of DMI.
            model: real(
                text(&dmi.join("product_name"))
                    .or_else(|| text(&sys.join("firmware/devicetree/base/model"))),
            ),
            chassis: text(&dmi.join("chassis_type"))
                .and_then(|kind| kind.parse().ok())
                .map(chassis)
                .unwrap_or_default()
                .to_owned(),
            firmware_version: real(text(&dmi.join("bios_version"))),
            cpu_model: cpu_model(&cpu),
            cpu_threads: cpu_threads(&cpu),
            memory_bytes: memory_bytes(&memory),
            architecture: text(&kernel.join("arch"))
                .unwrap_or_else(|| std::env::consts::ARCH.to_owned()),
            kernel: text_or_empty(&kernel.join("osrelease")),
            virtualization: String::new(),
        }
    }

    /// Prefers what systemd-hostnamed tells. Without it nothing changes.
    pub async fn add_hostnamed(&mut self, system: &zbus::Connection) {
        let proxy = HostnameProxy::builder(system)
            .cache_properties(CacheProperties::No)
            .build()
            .await;
        let proxy = match proxy {
            Ok(proxy) => proxy,
            Err(error) => {
                tracing::warn!(%error, "cannot use systemd-hostnamed");
                return;
            }
        };
        match proxy.hostname().await {
            Ok(name) => replace(&mut self.hostname, name),
            Err(error) => {
                tracing::info!(%error, "systemd-hostnamed does not answer, using sysfs only");
                return;
            }
        }
        // One missing property, as in another systemd version, does no harm.
        replace(&mut self.chassis, proxy.chassis().await.unwrap_or_default());
        replace(
            &mut self.vendor,
            proxy.hardware_vendor().await.unwrap_or_default(),
        );
        replace(
            &mut self.model,
            proxy.hardware_model().await.unwrap_or_default(),
        );
        replace(
            &mut self.firmware_version,
            proxy.firmware_version().await.unwrap_or_default(),
        );
    }
}

fn replace(value: &mut String, better: String) {
    let better = real(Some(better));
    if !better.is_empty() {
        *value = better;
    }
}

/// Removes the texts that mainboard makers forget to replace.
fn real(value: Option<String>) -> String {
    const PLACEHOLDERS: [&str; 8] = [
        "default string",
        "not applicable",
        "not specified",
        "o.e.m.",
        "system manufacturer",
        "system product name",
        "to be filled by o.e.m.",
        "undefined",
    ];
    value
        .filter(|value| !PLACEHOLDERS.contains(&value.trim().to_lowercase().as_str()))
        .unwrap_or_default()
}

/// The chassis types of the SMBIOS specification, with systemd's names.
fn chassis(kind: u32) -> &'static str {
    match kind {
        0x03 | 0x04 | 0x06 | 0x07 | 0x0d | 0x23 | 0x24 => "desktop",
        0x08 | 0x09 | 0x0a | 0x0e => "laptop",
        0x0b => "handset",
        0x11 | 0x17 | 0x1c | 0x1d => "server",
        0x1e => "tablet",
        0x1f | 0x20 => "convertible",
        _ => "",
    }
}

/// `key : value` lines, as in /proc/cpuinfo and /proc/meminfo.
fn fields(text: &str) -> impl Iterator<Item = (&str, &str)> {
    text.lines()
        .filter_map(|line| line.split_once(':'))
        .map(|(key, value)| (key.trim(), value.trim()))
}

fn cpu_model(cpuinfo: &str) -> String {
    // Most ARM kernels give no "model name". Some name the board's processor.
    let first: HashMap<_, _> = fields(cpuinfo).fold(HashMap::new(), |mut map, (key, value)| {
        map.entry(key).or_insert(value);
        map
    });
    ["model name", "Hardware"]
        .iter()
        .find_map(|key| first.get(key))
        .map(|name| name.split_whitespace().collect::<Vec<_>>().join(" "))
        .unwrap_or_default()
}

fn cpu_threads(cpuinfo: &str) -> u32 {
    fields(cpuinfo)
        .filter(|(key, _)| *key == "processor")
        .count()
        .try_into()
        .unwrap_or(u32::MAX)
}

fn memory_bytes(meminfo: &str) -> u64 {
    fields(meminfo)
        .find(|(key, _)| *key == "MemTotal")
        .and_then(|(_, value)| value.strip_suffix("kB")?.trim().parse::<u64>().ok())
        .and_then(|kibibytes| kibibytes.checked_mul(1024))
        .unwrap_or_default()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_an_x86_processor() {
        let text = "processor\t: 0\nmodel name\t: Intel(R) Core(TM)  i7\n\n\
                    processor\t: 1\nmodel name\t: Intel(R) Core(TM)  i7\n";
        assert_eq!(cpu_model(text), "Intel(R) Core(TM) i7");
        assert_eq!(cpu_threads(text), 2);
    }

    #[test]
    fn reads_an_arm_processor_without_a_name() {
        let text = "processor\t: 0\nCPU implementer\t: 0x41\nCPU part\t: 0xd0b\n";
        assert_eq!(cpu_model(text), "");
        assert_eq!(cpu_threads(text), 1);
    }

    #[test]
    fn reads_the_memory_size() {
        assert_eq!(
            memory_bytes("MemTotal:  16384 kB\nMemFree: 1 kB\n"),
            16_777_216
        );
        assert_eq!(memory_bytes("MemTotal: many\n"), 0);
    }

    #[test]
    fn drops_placeholders() {
        assert_eq!(real(Some("To Be Filled By O.E.M.".into())), "");
        assert_eq!(real(Some("Framework".into())), "Framework");
        assert_eq!(real(None), "");
    }
}
