//! Everything that the checks look at.

use std::path::{Path, PathBuf};

use nexus_core::{Dict, Error, Result, dict};
use nexus_hardware::devices::{self, Class};

use crate::packages::Packages;
use crate::vulkan;

const FLATHUB_ID: &str = "com.valvesoftware.Steam";
/// The PCI ID of NVIDIA.
const NVIDIA: u32 = 0x10de;

/// Where the facts come from. Tests put their own files here.
#[derive(Clone, Debug)]
pub struct Sources {
    /// The root of sysfs.
    pub sys: PathBuf,
    /// The root of procfs.
    pub proc: PathBuf,
    /// The root of devtmpfs.
    pub dev: PathBuf,
    /// The kernel modules, in one folder for each kernel.
    pub modules: PathBuf,
    /// What systemd loads at the start, for `ntsync`.
    pub modules_load: PathBuf,
    /// The database with the names of PCI devices.
    pub pci_ids: PathBuf,
    /// The folders of the Flatpak installations.
    pub flatpak: Vec<PathBuf>,
    pub vulkaninfo: PathBuf,
    pub dpkg: PathBuf,
    pub dpkg_query: PathBuf,
}

impl Default for Sources {
    fn default() -> Self {
        // The variables are those of Flatpak itself.
        let folder = |name| std::env::var_os(name).filter(|value| !value.is_empty());
        let data = folder("XDG_DATA_HOME")
            .map(PathBuf::from)
            .or_else(|| Some(PathBuf::from(folder("HOME")?).join(".local/share")));
        let user = folder("FLATPAK_USER_DIR")
            .map(PathBuf::from)
            .or_else(|| Some(data?.join("flatpak")));
        let system = folder("FLATPAK_SYSTEM_DIR").unwrap_or_else(|| "/var/lib/flatpak".into());
        Self {
            sys: "/sys".into(),
            proc: "/proc".into(),
            dev: "/dev".into(),
            modules: "/usr/lib/modules".into(),
            modules_load: "/usr/lib/modules-load.d/nexus-gaming.conf".into(),
            pci_ids: "/usr/share/misc/pci.ids".into(),
            flatpak: user.into_iter().chain([system.into()]).collect(),
            vulkaninfo: "vulkaninfo".into(),
            dpkg: "dpkg".into(),
            dpkg_query: "dpkg-query".into(),
        }
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub enum Steam {
    #[default]
    Missing,
    Package,
    Flatpak,
}

impl Steam {
    fn read(sources: &Sources, packages: &Packages) -> Self {
        if packages.has("steam-installer") || packages.has("steam-launcher") {
            return Self::Package;
        }
        let app = format!("app/{FLATHUB_ID}/current/active");
        if sources.flatpak.iter().any(|root| root.join(&app).exists()) {
            Self::Flatpak
        } else {
            Self::Missing
        }
    }

    pub fn to_dict(self) -> Dict {
        let (source, desktop_id) = match self {
            Self::Missing => ("", ""),
            Self::Package => ("package", "steam"),
            Self::Flatpak => ("flatpak", FLATHUB_ID),
        };
        dict! {
            "installed" => self != Self::Missing,
            "source" => source,
            "desktopId" => desktop_id,
        }
    }
}

/// A graphics processor.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Gpu {
    pub id: String,
    pub vendor: String,
    pub model: String,
    pub driver: String,
    pub driver_version: String,
    /// `None`: no Vulkan, or it is not known.
    pub vulkan: Option<vulkan::Version>,
    pub software: bool,
    /// The PCI IDs of vendor and device.
    pub pci: (u32, u32),
}

impl Gpu {
    pub fn is_nvidia(&self) -> bool {
        self.pci.0 == NVIDIA
    }

    pub fn to_dict(&self) -> Dict {
        let vulkan = self.vulkan.map(|version| version.to_string());
        dict! {
            "id" => self.id.as_str(),
            "vendor" => self.vendor.as_str(),
            "model" => self.model.as_str(),
            "driver" => self.driver.as_str(),
            "driverVersion" => self.driver_version.as_str(),
            "vulkan" => vulkan.unwrap_or_default(),
            "software" => self.software,
        }
    }

    /// Adds what Vulkan tells. `only` is true if there is no other processor.
    fn add_vulkan(&mut self, found: &[vulkan::Device], only: bool) {
        let real = || found.iter().filter(|device| !device.software);
        let own = real()
            .filter(|device| device.id == self.pci)
            .max_by_key(|device| device.version)
            // A virtual one can report the IDs of the processor behind it.
            .or_else(|| real().next().filter(|_| only && real().count() == 1));
        if let Some(own) = own {
            self.vulkan = Some(own.version);
            if self.driver_version.is_empty() {
                own.driver_version.clone_into(&mut self.driver_version);
            }
        } else if let Some(software) = found.iter().find(|device| device.software) {
            self.vulkan = Some(software.version);
            self.software = true;
        }
    }
}

/// The kernel's fast implementation of Windows synchronization.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub enum Ntsync {
    Ready,
    /// It is loaded at the next start.
    AfterRestart,
    /// The kernel has it, but nothing loads it.
    NotLoaded,
    #[default]
    NotInKernel,
}

/// What changes with packages. Quick to read.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Software {
    pub packages: Packages,
    pub steam: Steam,
    /// The version of the NVIDIA kernel module that runs.
    pub nvidia_loaded: Option<String>,
}

impl Software {
    pub async fn read(sources: &Sources) -> Result<Self> {
        let packages = Packages::read(&sources.dpkg, &sources.dpkg_query).await?;
        Ok(Self {
            steam: Steam::read(sources, &packages),
            nvidia_loaded: devices::text(&sources.sys.join("module/nvidia/version")),
            packages,
        })
    }
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Facts {
    pub software: Software,
    pub gpus: Vec<Gpu>,
    /// `None` if `vulkaninfo` gave no answer.
    pub vulkan: Option<Vec<vulkan::Device>>,
    pub ntsync: Ntsync,
    pub max_map_count: Option<u64>,
}

impl Facts {
    pub async fn read(sources: &Sources) -> Result<Self> {
        let software = Software::read(sources).await?;
        let vulkan = vulkan::devices(&sources.vulkaninfo)
            .await
            .inspect_err(|error| tracing::warn!(%error, "cannot check Vulkan"))
            .ok();
        let paths = sources.clone();
        let files = move || {
            (
                read_gpus(&paths),
                read_ntsync(&paths),
                devices::text(&paths.proc.join("sys/vm/max_map_count")),
            )
        };
        let (mut gpus, ntsync, max_map_count) = tokio::task::spawn_blocking(files)
            .await
            .map_err(|error| Error::Failed(format!("cannot read the hardware: {error}")))?;
        let only = gpus.len() == 1;
        for gpu in &mut gpus {
            if gpu.driver == "nvidia" {
                gpu.driver_version = software.nvidia_loaded.clone().unwrap_or_default();
            }
            gpu.add_vulkan(vulkan.as_deref().unwrap_or_default(), only);
        }
        Ok(Self {
            software,
            gpus,
            vulkan,
            ntsync,
            max_map_count: max_map_count.and_then(|text| text.parse().ok()),
        })
    }
}

fn read_gpus(sources: &Sources) -> Vec<Gpu> {
    devices::read(&sources.sys, &sources.pci_ids)
        .into_iter()
        .filter(|device| device.class == Some(Class::Gpu))
        .map(|device| {
            let folder = device
                .id
                .strip_prefix("pci:")
                .map(|name| sources.sys.join("bus/pci/devices").join(name));
            let number = |file| {
                folder
                    .as_deref()
                    .and_then(|folder| devices::hex(folder, file))
                    .unwrap_or_default()
            };
            Gpu {
                pci: (number("vendor"), number("device")),
                id: device.id,
                vendor: device.vendor,
                model: device.model,
                driver: device.driver,
                ..Gpu::default()
            }
        })
        .collect()
}

fn read_ntsync(sources: &Sources) -> Ntsync {
    if sources.dev.join("ntsync").exists() {
        return Ntsync::Ready;
    }
    let release = devices::text_or_empty(&sources.proc.join("sys/kernel/osrelease"));
    if !has_module(&sources.modules.join(release), "ntsync") {
        Ntsync::NotInKernel
    } else if sources.modules_load.exists() {
        Ntsync::AfterRestart
    } else {
        Ntsync::NotLoaded
    }
}

/// Whether `modules.dep` names the module, in lines such as
/// `kernel/drivers/misc/ntsync.ko.zst:`.
fn has_module(folder: &Path, name: &str) -> bool {
    let file = format!("/{name}.ko");
    std::fs::read_to_string(folder.join("modules.dep")).is_ok_and(|list| {
        list.lines()
            .filter_map(|line| line.split(':').next())
            .any(|path| path.contains(&file))
    })
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::vulkan::{Device, Version};

    fn device(id: (u32, u32), version: Version, software: bool) -> Device {
        Device {
            version,
            id,
            software,
            driver_version: "26.2.4".into(),
        }
    }

    fn gpu(pci: (u32, u32), found: &[Device], only: bool) -> Gpu {
        let mut gpu = Gpu {
            pci,
            ..Gpu::default()
        };
        gpu.add_vulkan(found, only);
        gpu
    }

    #[test]
    fn matches_vulkan_with_the_hardware() {
        let found = [
            device((0x10005, 0), Version(1, 4, 354), true),
            device((0x8086, 1), Version(1, 3, 1), false),
            device((0x1002, 2), Version(1, 4, 2), false),
        ];
        let intel = gpu((0x8086, 1), &found, false);
        assert_eq!(intel.vulkan, Some(Version(1, 3, 1)));
        assert_eq!(intel.driver_version, "26.2.4");
        assert!(!intel.software);
        // Nothing drives this one.
        let nvidia = gpu((NVIDIA, 3), &found, false);
        assert_eq!(nvidia.vulkan, Some(Version(1, 4, 354)));
        assert!(nvidia.software);
        assert_eq!(nvidia.driver_version, "");
        assert_eq!(gpu((NVIDIA, 3), &[], true).vulkan, None);
    }

    #[test]
    fn accepts_other_ids_in_a_virtual_machine() {
        let found = [device((0x1002, 2), Version(1, 4, 2), false)];
        assert!(!gpu((0x1af4, 0x1050), &found, true).software);
        assert_eq!(gpu((0x1af4, 0x1050), &found, false).vulkan, None);
    }
}
