//! What dpkg knows about the packages that matter for games.

use std::path::Path;
use std::time::Duration;

use nexus_core::{Error, Result, process};

const LIMIT: Duration = Duration::from_secs(20);
const NVIDIA: &str = "libnvidia-gl-";
/// The architecture of Steam and of many older games.
pub const I386: &str = "i386";
const NAMES: [&str; 7] = [
    "steam-installer",
    // Valve's own package.
    "steam-launcher",
    "steam-devices",
    "gamemode",
    "mangohud",
    "mesa-vulkan-drivers",
    "libnvidia-gl-*",
];

#[derive(Clone, Debug, PartialEq)]
struct Package {
    name: String,
    architecture: String,
    version: String,
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Packages {
    installed: Vec<Package>,
    /// dpkg accepts 32-bit packages.
    pub i386: bool,
}

/// The NVIDIA libraries of one version.
#[derive(Clone, Debug, PartialEq)]
pub struct Nvidia {
    /// The package, such as `libnvidia-gl-580`.
    pub package: String,
    /// The version that the kernel module must have, such as `580.95.05`.
    pub version: String,
    /// The version of the 32-bit package, if it is installed.
    pub i386: Option<String>,
}

impl Packages {
    /// Asks dpkg. Fails with `NotAvailable` on a system without it.
    pub async fn read(dpkg: &Path, dpkg_query: &Path) -> Result<Self> {
        let foreign = process::output(dpkg, &["--print-foreign-architectures"], LIMIT).await?;
        let mut arguments = vec![
            "-W",
            "-f",
            "${Package} ${Architecture} ${Version} ${db:Status-Status}\n",
            "--",
        ];
        arguments.extend(NAMES);
        let query = process::output(dpkg_query, &arguments, LIMIT).await?;
        // 1: it does not know one of them, but prints the others.
        if !foreign.status.success() || !matches!(query.status.code(), Some(0 | 1)) {
            return Err(Error::Failed("dpkg cannot read its database".into()));
        }
        Ok(Self::parse(
            &String::from_utf8_lossy(&query.stdout),
            &String::from_utf8_lossy(&foreign.stdout),
        ))
    }

    pub fn parse(list: &str, foreign: &str) -> Self {
        let installed = list
            .lines()
            .filter_map(|line| {
                let mut words = line.strip_suffix(" installed")?.split(' ');
                Some(Package {
                    name: words.next()?.to_owned(),
                    architecture: words.next()?.to_owned(),
                    version: words.next()?.to_owned(),
                })
            })
            .collect();
        Self {
            installed,
            i386: foreign.lines().any(|line| line.trim() == I386),
        }
    }

    /// Whether the package for the architecture of the system is installed.
    pub fn has(&self, name: &str) -> bool {
        self.installed
            .iter()
            .any(|package| package.name == name && package.architecture != I386)
    }

    pub fn has_i386(&self, name: &str) -> bool {
        self.version_i386(name).is_some()
    }

    fn version_i386(&self, name: &str) -> Option<&str> {
        self.installed
            .iter()
            .find(|package| package.name == name && package.architecture == I386)
            .map(|package| upstream(&package.version))
    }

    /// The installed NVIDIA libraries. After a change of the series an empty
    /// package with the old name can remain, so the one that fits the `loaded`
    /// kernel module counts, or else the newest.
    pub fn nvidia(&self, loaded: Option<&str>) -> Option<Nvidia> {
        self.installed
            .iter()
            .filter(|package| package.name.starts_with(NVIDIA) && package.architecture != I386)
            .max_by_key(|package| {
                let version = upstream(&package.version);
                let numbers: Vec<u32> = version
                    .split('.')
                    .map(|part| part.parse().unwrap_or(0))
                    .collect();
                (Some(version) == loaded, numbers)
            })
            .map(|package| Nvidia {
                package: package.name.clone(),
                version: upstream(&package.version).to_owned(),
                i386: self.version_i386(&package.name).map(str::to_owned),
            })
    }
}

/// `580.95.05` from `580.95.05-0ubuntu1`.
fn upstream(version: &str) -> &str {
    let version = version.split_once(':').map_or(version, |(_, rest)| rest);
    version.rsplit_once('-').map_or(version, |(start, _)| start)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn tells_the_architectures_apart() {
        let packages = Packages::parse(
            "mesa-vulkan-drivers amd64 26.2.4-1ubuntu1 installed\n\
             steam-devices all 1:1.0.0.85~ds-2build1 installed\n\
             gamemode amd64 1.8.2-2build1 config-files\n\
             mangohud i386 0.8.2-1 installed\n",
            "arm64\ni386\n",
        );
        assert!(packages.i386);
        assert!(packages.has("mesa-vulkan-drivers"));
        assert!(!packages.has_i386("mesa-vulkan-drivers"));
        assert!(packages.has("steam-devices"));
        assert!(!packages.has("gamemode"), "it was removed");
        assert!(!packages.has("mangohud"));
        assert!(!Packages::parse("", "").i386);
    }

    #[test]
    fn finds_the_nvidia_libraries() {
        let packages = Packages::parse(
            "libnvidia-gl-575 amd64 575.64.03-0ubuntu4 installed\n\
             libnvidia-gl-580 amd64 580.95.05-0ubuntu1 installed\n\
             libnvidia-gl-580 i386 580.95.05-0ubuntu1 installed\n",
            "i386",
        );
        let nvidia = packages.nvidia(None).unwrap();
        assert_eq!(nvidia.package, "libnvidia-gl-580");
        assert_eq!(nvidia.version, "580.95.05");
        assert_eq!(nvidia.i386.as_deref(), Some("580.95.05"));
        let loaded = packages.nvidia(Some("575.64.03")).unwrap();
        assert_eq!(loaded.package, "libnvidia-gl-575");
        assert_eq!(loaded.i386, None);
        assert_eq!(Packages::default().nvidia(None), None);
    }

    #[test]
    fn reads_versions() {
        assert_eq!(upstream("1:1.0-2-3"), "1.0-2");
        assert_eq!(upstream("580.95.05"), "580.95.05");
    }
}
