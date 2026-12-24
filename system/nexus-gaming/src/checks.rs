//! Judges the facts. Nothing here touches the system.

use nexus_core::{Dict, dict};

use crate::facts::{Facts, Gpu, Ntsync, Software, Steam};
use crate::vulkan::Version;

/// What DXVK 2 and VKD3D-Proton need.
const NEEDED: Version = Version(1, 3, 0);
/// What DXVK 3 needs.
const WANTED: Version = Version(1, 4, 0);
/// Ubuntu's value. Some games fail with the 65530 of the kernel.
const MAP_COUNT: u64 = 1_048_576;

const INSTALL: &str = "install";
const INSTALL_DRIVER: &str = "install-driver";
const UPDATE: &str = "update";
const RESTART: &str = "restart";

/// The order says how bad it is.
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
pub enum State {
    Good,
    Unknown,
    Advice,
    Problem,
}

impl State {
    fn as_str(self) -> &'static str {
        match self {
            Self::Good => "good",
            Self::Unknown => "unknown",
            Self::Advice => "advice",
            Self::Problem => "problem",
        }
    }
}

/// The result of a check, without its name.
#[derive(Clone, Debug, PartialEq)]
struct Verdict {
    state: State,
    message: String,
    action: &'static str,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Check {
    id: &'static str,
    verdict: Verdict,
}

impl Check {
    pub fn to_dict(&self) -> Dict {
        dict! {
            "id" => self.id,
            "state" => self.verdict.state.as_str(),
            "message" => self.verdict.message.as_str(),
            "action" => self.verdict.action,
        }
    }
}

fn verdict(state: State, message: impl Into<String>, action: &'static str) -> Verdict {
    Verdict {
        state,
        message: message.into(),
        action,
    }
}

fn good(message: impl Into<String>) -> Verdict {
    verdict(State::Good, message, "")
}

/// The packages to install. An entry can name its architecture.
pub fn missing(software: &Software) -> Vec<String> {
    let packages = &software.packages;
    let mut missing = Vec::new();
    // Without 32-bit packages apt cannot install Steam either.
    if software.steam == Steam::Missing && packages.i386 {
        missing.push("steam-installer".to_owned());
    }
    for name in ["steam-devices", "gamemode", "mangohud"] {
        if !packages.has(name) {
            missing.push(name.to_owned());
        }
    }
    missing.extend(missing_i386(software));
    missing
}

/// The missing 32-bit graphics drivers.
fn missing_i386(software: &Software) -> Vec<String> {
    let packages = &software.packages;
    // Steam from Flathub brings its own.
    if !packages.i386 || software.steam == Steam::Flatpak {
        return Vec::new();
    }
    let nvidia = packages.nvidia(software.nvidia_loaded.as_deref());
    ["mesa-vulkan-drivers".to_owned()]
        .into_iter()
        .chain(nvidia.map(|nvidia| nvidia.package))
        .filter(|name| !packages.has_i386(name))
        .map(|name| format!("{name}:i386"))
        .collect()
}

/// All checks, in the order of the contract.
pub fn all(facts: &Facts) -> Vec<Check> {
    let software = &facts.software;
    let graphics = graphics_driver(facts);
    let vulkan = vulkan(facts, graphics.action);
    let checks = [
        ("graphics-driver", graphics),
        ("vulkan", vulkan),
        ("vulkan-32bit", vulkan_32bit(software)),
        ("architecture-32bit", architecture_32bit(software)),
        ("steam", steam(software)),
        (
            "controllers",
            helper(
                software,
                "steam-devices",
                "Games can use controllers.",
                "Without steam-devices some controllers do not work in Steam.",
            ),
        ),
        (
            "gamemode",
            helper(
                software,
                "gamemode",
                "GameMode is installed.",
                "GameMode is not installed. It can make games run faster.",
            ),
        ),
        (
            "overlay",
            helper(
                software,
                "mangohud",
                "MangoHud is installed.",
                "MangoHud is not installed. It shows the frame rate in games.",
            ),
        ),
        ("ntsync", ntsync(facts.ntsync)),
        ("memory-maps", memory_maps(facts.max_map_count)),
    ];
    checks
        .into_iter()
        .map(|(id, verdict)| Check { id, verdict })
        .collect()
}

fn graphics_driver(facts: &Facts) -> Verdict {
    let mut worst: Option<Verdict> = None;
    for (index, gpu) in facts.gpus.iter().enumerate() {
        let mut new = match &*gpu.driver {
            // Given to a virtual machine.
            "vfio-pci" => continue,
            _ if gpu.is_nvidia() => nvidia_driver(gpu, &facts.software),
            "" => verdict(
                State::Problem,
                format!(
                    "No driver runs for {}. A newer kernel may have one.",
                    gpu.model
                ),
                UPDATE,
            ),
            driver => good(format!("The driver {driver} runs.")),
        };
        // A laptop can switch off the second one.
        let others = facts.gpus.iter().enumerate();
        let other_runs = others
            .filter(|(other, _)| *other != index)
            .any(|(_, gpu)| !gpu.driver.is_empty() && gpu.driver != "vfio-pci");
        if gpu.driver.is_empty() && other_runs {
            new.state = new.state.min(State::Advice);
        }
        if worst.as_ref().is_none_or(|worst| worst.state < new.state) {
            worst = Some(new);
        }
    }
    worst.unwrap_or_else(|| verdict(State::Unknown, "No graphics processor was found.", ""))
}

fn nvidia_driver(gpu: &Gpu, software: &Software) -> Verdict {
    let loaded = software.nvidia_loaded.as_deref();
    let installed = software.packages.nvidia(loaded);
    match (&*gpu.driver, installed) {
        ("nvidia", installed) => {
            let running = loaded.unwrap_or("of an unknown version");
            match installed {
                Some(installed) if loaded.is_some_and(|loaded| loaded != installed.version) => {
                    verdict(
                        State::Problem,
                        format!(
                            "The NVIDIA driver {} is installed, but {running} still runs until \
                             you restart.",
                            installed.version
                        ),
                        RESTART,
                    )
                }
                _ => good(format!("The NVIDIA driver {running} runs.")),
            }
        }
        (driver, Some(installed)) => verdict(
            if driver.is_empty() {
                State::Problem
            } else {
                State::Advice
            },
            format!(
                "The NVIDIA driver {} is installed, but does not run. Restart the computer; if \
                 that does not help, Secure Boot may block the driver.",
                installed.version
            ),
            RESTART,
        ),
        ("", None) => verdict(
            State::Problem,
            format!("No driver runs for {}.", gpu.model),
            INSTALL_DRIVER,
        ),
        (driver, None) => verdict(
            State::Advice,
            format!(
                "{} runs with the free driver {driver}. Most games are faster with the driver \
                 from NVIDIA.",
                gpu.model
            ),
            INSTALL_DRIVER,
        ),
    }
}

/// `driver_action` is what helps the graphics driver, which comes first.
fn vulkan(facts: &Facts, driver_action: &'static str) -> Verdict {
    let Some(devices) = &facts.vulkan else {
        return verdict(
            State::Unknown,
            "Vulkan could not be checked, because vulkaninfo is missing or failed.",
            "",
        );
    };
    let or = |fallback| {
        if driver_action.is_empty() {
            fallback
        } else {
            driver_action
        }
    };
    let best = devices
        .iter()
        .filter(|device| !device.software)
        .map(|device| device.version)
        .max();
    match best {
        Some(version) if version >= WANTED => good(format!("Vulkan {version} works.")),
        Some(version) if version >= NEEDED => verdict(
            State::Advice,
            format!(
                "Vulkan {version} works, but newer versions of Proton want 1.4. A newer graphics \
                 driver may offer it."
            ),
            or(UPDATE),
        ),
        Some(version) => verdict(
            State::Problem,
            format!("The graphics driver only offers Vulkan {version}. Proton needs 1.3."),
            or(""),
        ),
        None if devices.is_empty() => verdict(State::Problem, "No Vulkan driver works.", or("")),
        None => verdict(
            State::Problem,
            "The processor draws everything, because no graphics processor offers Vulkan. This \
             is too slow for most games.",
            or(""),
        ),
    }
}

fn vulkan_32bit(software: &Software) -> Verdict {
    if software.steam == Steam::Flatpak {
        return good("Steam from Flathub brings its own 32-bit graphics drivers.");
    }
    if !software.packages.i386 {
        return verdict(
            State::Problem,
            "The 32-bit graphics drivers cannot be installed while 32-bit packages are off.",
            "",
        );
    }
    let missing = missing_i386(software);
    if !missing.is_empty() {
        return verdict(
            State::Problem,
            format!(
                "Steam and older games need 32-bit graphics drivers: {}.",
                missing.join(", ")
            ),
            INSTALL,
        );
    }
    // Libraries of another version than the kernel module do not work.
    if let Some(loaded) = &software.nvidia_loaded
        && let Some(nvidia) = software.packages.nvidia(Some(loaded))
        && let Some(i386) = nvidia.i386
        && i386 != *loaded
    {
        let action = if i386 == nvidia.version {
            RESTART
        } else {
            UPDATE
        };
        return verdict(
            State::Problem,
            format!("The 32-bit NVIDIA libraries are {i386}, but the driver {loaded} runs."),
            action,
        );
    }
    good("The 32-bit graphics drivers are installed.")
}

fn architecture_32bit(software: &Software) -> Verdict {
    if software.packages.i386 {
        good("32-bit packages can be installed.")
    } else if software.steam == Steam::Flatpak {
        good("32-bit packages are off. Steam from Flathub does not need them.")
    } else {
        verdict(
            State::Problem,
            "32-bit packages are off. An administrator can turn them on with \"dpkg \
             --add-architecture i386\" and \"apt update\".",
            "",
        )
    }
}

fn steam(software: &Software) -> Verdict {
    match software.steam {
        Steam::Package => good("Steam is installed."),
        Steam::Flatpak => good("Steam is installed from Flathub."),
        Steam::Missing if software.packages.i386 => {
            verdict(State::Problem, "Steam is not installed.", INSTALL)
        }
        Steam::Missing => verdict(
            State::Problem,
            "Steam is not installed, and its package needs 32-bit packages, which are off.",
            "",
        ),
    }
}

/// A package that helps, but is not needed.
fn helper(software: &Software, package: &str, there: &str, missing: &str) -> Verdict {
    if software.packages.has(package) {
        good(there)
    } else {
        verdict(State::Advice, missing, INSTALL)
    }
}

fn ntsync(ntsync: Ntsync) -> Verdict {
    match ntsync {
        Ntsync::Ready => good("The kernel helps Proton with NTSYNC."),
        Ntsync::AfterRestart => verdict(
            State::Advice,
            "NTSYNC, which makes some games run faster, starts with the next restart.",
            RESTART,
        ),
        Ntsync::NotLoaded => verdict(
            State::Advice,
            "The kernel module ntsync, which makes some games run faster, is not loaded.",
            "",
        ),
        Ntsync::NotInKernel => verdict(
            State::Advice,
            "This kernel has no NTSYNC. Games work, but some run slower.",
            "",
        ),
    }
}

fn memory_maps(count: Option<u64>) -> Verdict {
    match count {
        None => verdict(
            State::Unknown,
            "The limit for memory maps could not be read.",
            "",
        ),
        Some(count) if count >= MAP_COUNT => good("Games can use enough memory maps."),
        Some(count) => verdict(
            State::Advice,
            format!(
                "Some games need more memory maps than the {count} that vm.max_map_count allows. \
                 Ubuntu's value is {MAP_COUNT}."
            ),
            "",
        ),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::packages::Packages;
    use crate::vulkan::Device;

    const COMPLETE: &str = "steam-installer amd64 1 installed\n\
        steam-devices all 1 installed\n\
        gamemode amd64 1 installed\n\
        mangohud amd64 1 installed\n\
        mesa-vulkan-drivers amd64 1 installed\n\
        mesa-vulkan-drivers i386 1 installed\n";
    const NVIDIA_64: &str = "libnvidia-gl-580 amd64 580.95.05-0ubuntu1 installed\n";
    const NVIDIA_32: &str = "libnvidia-gl-580 i386 580.95.05-0ubuntu1 installed\n";

    fn device(version: Version, software: bool) -> Device {
        Device {
            version,
            id: (0, 0),
            software,
            driver_version: String::new(),
        }
    }

    fn gpu(vendor: u32, driver: &str) -> Gpu {
        Gpu {
            model: "Card".into(),
            driver: driver.into(),
            pci: (vendor, 1),
            ..Gpu::default()
        }
    }

    fn software(list: &str, steam: Steam, loaded: Option<&str>) -> Software {
        Software {
            packages: Packages::parse(list, "i386"),
            steam,
            nvidia_loaded: loaded.map(str::to_owned),
        }
    }

    /// A computer with everything, and an AMD card.
    fn complete() -> Facts {
        Facts {
            software: software(COMPLETE, Steam::Package, None),
            gpus: vec![gpu(0x1002, "amdgpu")],
            vulkan: Some(vec![device(Version(1, 4, 2), false)]),
            ntsync: Ntsync::Ready,
            max_map_count: Some(MAP_COUNT),
        }
    }

    fn nvidia(driver: &str, list: &str, loaded: Option<&str>) -> Facts {
        let list = format!("{COMPLETE}{list}");
        Facts {
            software: software(&list, Steam::Package, loaded),
            gpus: vec![gpu(0x10de, driver)],
            ..complete()
        }
    }

    fn result(facts: &Facts, id: &str) -> (State, &'static str) {
        let checks = all(facts);
        let check = checks.iter().find(|check| check.id == id).unwrap();
        (check.verdict.state, check.verdict.action)
    }

    #[test]
    fn a_complete_computer_is_good() {
        let checks = all(&complete());
        let ids: Vec<_> = checks.iter().map(|check| check.id).collect();
        assert_eq!(
            ids,
            [
                "graphics-driver",
                "vulkan",
                "vulkan-32bit",
                "architecture-32bit",
                "steam",
                "controllers",
                "gamemode",
                "overlay",
                "ntsync",
                "memory-maps",
            ]
        );
        for check in &checks {
            assert_eq!(check.verdict.state, State::Good, "{check:?}");
            assert_eq!(check.verdict.action, "", "{check:?}");
        }
        assert!(missing(&complete().software).is_empty());
    }

    #[test]
    fn a_fresh_computer_misses_everything() {
        let facts = Facts {
            software: software(NVIDIA_64, Steam::Missing, Some("580.95.05")),
            ..Facts::default()
        };
        assert_eq!(
            missing(&facts.software),
            [
                "steam-installer",
                "steam-devices",
                "gamemode",
                "mangohud",
                "mesa-vulkan-drivers:i386",
                "libnvidia-gl-580:i386",
            ]
        );
        for (id, state) in [
            ("vulkan-32bit", State::Problem),
            ("steam", State::Problem),
            ("controllers", State::Advice),
            ("gamemode", State::Advice),
            ("overlay", State::Advice),
        ] {
            assert_eq!(result(&facts, id), (state, INSTALL), "{id}");
        }
        assert_eq!(result(&facts, "architecture-32bit").0, State::Good);
        assert_eq!(result(&facts, "graphics-driver"), (State::Unknown, ""));
        assert_eq!(result(&facts, "vulkan"), (State::Unknown, ""));
        assert_eq!(result(&facts, "memory-maps"), (State::Unknown, ""));
    }

    #[test]
    fn installs_no_32_bit_package_while_they_are_off() {
        let mut facts = complete();
        facts.software = Software::default();
        assert_eq!(
            missing(&facts.software),
            ["steam-devices", "gamemode", "mangohud"]
        );
        for id in ["vulkan-32bit", "architecture-32bit", "steam"] {
            assert_eq!(result(&facts, id), (State::Problem, ""), "{id}");
        }
    }

    #[test]
    fn steam_from_flathub_needs_no_32_bit_packages() {
        let mut facts = complete();
        facts.software = Software {
            steam: Steam::Flatpak,
            ..Software::default()
        };
        assert_eq!(
            missing(&facts.software),
            ["steam-devices", "gamemode", "mangohud"]
        );
        for id in ["vulkan-32bit", "architecture-32bit", "steam"] {
            assert_eq!(result(&facts, id), (State::Good, ""), "{id}");
        }
    }

    #[test]
    fn judges_the_nvidia_driver() {
        let both = format!("{NVIDIA_64}{NVIDIA_32}");
        let running = Some("580.95.05");
        for (driver, list, loaded, expected) in [
            ("nvidia", &*both, running, (State::Good, "")),
            (
                "nvidia",
                &both,
                Some("580.82.07"),
                (State::Problem, RESTART),
            ),
            // Installed without a package.
            ("nvidia", "", running, (State::Good, "")),
            ("nouveau", "", None, (State::Advice, INSTALL_DRIVER)),
            ("nouveau", &both, None, (State::Advice, RESTART)),
            ("", "", None, (State::Problem, INSTALL_DRIVER)),
            ("", &both, None, (State::Problem, RESTART)),
        ] {
            let facts = nvidia(driver, list, loaded);
            assert_eq!(
                result(&facts, "graphics-driver"),
                expected,
                "{driver} {loaded:?}"
            );
        }
    }

    #[test]
    fn judges_other_drivers() {
        let mut facts = complete();
        facts.gpus = vec![gpu(0x1002, "")];
        assert_eq!(result(&facts, "graphics-driver"), (State::Problem, UPDATE));
        // Another one draws.
        facts.gpus.push(gpu(0x8086, "i915"));
        assert_eq!(result(&facts, "graphics-driver"), (State::Advice, UPDATE));
        facts.gpus[0].driver = "vfio-pci".into();
        assert_eq!(result(&facts, "graphics-driver"), (State::Good, ""));
    }

    #[test]
    fn the_32_bit_libraries_must_fit_the_driver() {
        let both = format!("{NVIDIA_64}{NVIDIA_32}");
        let state =
            |list: &str, loaded| result(&nvidia("nvidia", list, Some(loaded)), "vulkan-32bit");
        assert_eq!(state(&both, "580.95.05"), (State::Good, ""));
        assert_eq!(state(NVIDIA_64, "580.95.05"), (State::Problem, INSTALL));
        assert_eq!(state(&both, "580.82.07"), (State::Problem, RESTART));
        let old = NVIDIA_32.replace("95", "82");
        assert_eq!(
            state(&format!("{NVIDIA_64}{old}"), "580.95.05"),
            (State::Problem, UPDATE)
        );
    }

    #[test]
    fn judges_vulkan() {
        let state = |devices: Vec<Device>| {
            let facts = Facts {
                vulkan: Some(devices),
                ..complete()
            };
            result(&facts, "vulkan")
        };
        let software = device(Version(1, 4, 354), true);
        let hardware = |minor| device(Version(1, minor, 290), false);
        assert_eq!(state(vec![software.clone(), hardware(4)]).0, State::Good);
        assert_eq!(state(vec![hardware(3)]), (State::Advice, UPDATE));
        assert_eq!(state(vec![hardware(2)]), (State::Problem, ""));
        assert_eq!(state(vec![software]), (State::Problem, ""));
        assert_eq!(state(vec![]), (State::Problem, ""));
        // The missing driver is the reason.
        let mut facts = nvidia("", "", None);
        facts.vulkan = Some(vec![]);
        assert_eq!(result(&facts, "vulkan"), (State::Problem, INSTALL_DRIVER));
    }

    #[test]
    fn judges_the_kernel() {
        let mut facts = complete();
        for (ntsync, action) in [
            (Ntsync::AfterRestart, RESTART),
            (Ntsync::NotLoaded, ""),
            (Ntsync::NotInKernel, ""),
        ] {
            facts.ntsync = ntsync;
            assert_eq!(result(&facts, "ntsync"), (State::Advice, action));
        }
        facts.max_map_count = Some(65530);
        assert_eq!(result(&facts, "memory-maps"), (State::Advice, ""));
    }
}
