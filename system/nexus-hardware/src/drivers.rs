//! Extra drivers, as the `ubuntu-drivers` tool finds them.
//!
//! The tool compares the hardware with the `Modaliases` of all packages that
//! apt knows. It needs no root rights for the two commands used here.

use std::collections::HashSet;
use std::ffi::OsStr;
use std::path::Path;
use std::process::{Output, Stdio};
use std::time::Duration;

use nexus_core::{Dict, Error, Result, dict};
use tokio::process::Command;

/// The tool reads the lists of all packages, which takes seconds on a slow disk.
const TIMEOUT: Duration = Duration::from_secs(120);

/// A package that makes a device work, or work better.
#[derive(Clone, Debug, PartialEq)]
pub struct Driver {
    pub package: String,
    pub device: String,
    pub vendor: String,
    pub recommended: bool,
    pub free: bool,
    pub installed: bool,
    /// Ubuntu installs it by default, next to a module in the kernel.
    pub builtin: bool,
}

impl Driver {
    pub fn to_dict(&self) -> Dict {
        dict! {
            "package" => self.package.as_str(),
            "device" => self.device.as_str(),
            "vendor" => self.vendor.as_str(),
            "recommended" => self.recommended,
            "free" => self.free,
            "installed" => self.installed,
        }
    }
}

/// Runs `ubuntu-drivers devices`.
pub async fn list(tool: &Path) -> Result<Vec<Driver>> {
    let output = run(tool, &["devices"]).await?;
    let mut drivers = parse_devices(&output)?;
    let packages: Vec<_> = drivers.iter().map(|driver| &*driver.package).collect();
    let installed = installed(&packages).await?;
    for driver in &mut drivers {
        driver.installed = installed.contains(&driver.package);
    }
    Ok(drivers)
}

/// Reads blocks like this one, which an empty line ends:
///
/// ```text
/// == /sys/devices/pci0000:00/0000:00:01.0/0000:01:00.0 ==
/// modalias : pci:v000010DEd00002684sv00001043sd0000889Dbc03sc00i00
/// vendor   : NVIDIA Corporation
/// model    : AD102 [GeForce RTX 4090]
/// driver   : nvidia-driver-580 - distro non-free recommended
/// ```
///
/// Detection plugins give a name instead of a path and leave out the details.
fn parse_devices(output: &str) -> Result<Vec<Driver>> {
    let mut drivers: Vec<Driver> = Vec::new();
    let mut device = None;
    // Where the drivers of the current device start.
    let mut start = 0;
    for line in output.lines() {
        if let Some(name) = line
            .strip_prefix("== ")
            .and_then(|line| line.strip_suffix(" =="))
        {
            let name = name.rsplit('/').next().unwrap_or(name);
            device = Some((name.to_owned(), String::new()));
            start = drivers.len();
            continue;
        }
        let Some((device, vendor)) = &mut device else {
            if line.trim().is_empty() {
                continue;
            }
            // The tool prints errors of apt here and still reports success.
            return Err(Error::Failed(format!("ubuntu-drivers: {}", line.trim())));
        };
        let Some((key, value)) = line.split_once(':') else {
            continue;
        };
        let value = value.trim();
        match key.trim() {
            "vendor" => value.clone_into(vendor),
            "model" => value.clone_into(device),
            "driver" => {
                let Some((package, flags)) = value.split_once(" - ") else {
                    continue;
                };
                if !is_package_name(package) {
                    continue;
                }
                let has = |flag| flags.split_whitespace().any(|word| word == flag);
                drivers.push(Driver {
                    package: package.to_owned(),
                    device: device.clone(),
                    vendor: vendor.clone(),
                    recommended: has("recommended"),
                    free: has("free"),
                    installed: false,
                    builtin: has("builtin"),
                });
                // The tool prints them in random order.
                drivers[start..]
                    .sort_by(|a, b| (b.recommended, &a.package).cmp(&(a.recommended, &b.package)));
            }
            _ => {}
        }
    }
    Ok(drivers)
}

/// Which of the packages are installed.
async fn installed(packages: &[&str]) -> Result<HashSet<String>> {
    if packages.is_empty() {
        return Ok(HashSet::new());
    }
    let mut arguments = vec!["-W", "-f", "${Package} ${db:Status-Status}\n", "--"];
    arguments.extend(packages);
    // It fails when it does not know one of them, but prints the others.
    let output = output(Path::new("dpkg-query"), &arguments).await?;
    Ok(String::from_utf8_lossy(&output.stdout)
        .lines()
        .filter_map(|line| line.strip_suffix(" installed"))
        .map(str::to_owned)
        .collect())
}

/// Finds the package with ready kernel modules for a driver. Without it apt
/// would choose to build them here, which needs a compiler and gives modules
/// that Secure Boot rejects.
pub async fn kernel_modules(tool: &Path, sys: &Path, driver: &str) -> Result<Option<String>> {
    // Prints nothing, or not this driver, if the modules have to be built.
    let output = run(tool, &["list"]).await?;
    let modules = parse_modules(&output, driver);
    let built_here = match &modules {
        None => true,
        Some(None) => driver.ends_with("-dkms"),
        Some(Some(package)) => package.contains("-dkms"),
    };
    if built_here && secure_boot(sys) {
        return Err(Error::Failed(format!(
            "{driver} needs kernel modules that are built on this computer. Secure Boot does not \
             load them until you enroll a key, which only \"ubuntu-drivers install --include-dkms\" \
             in a terminal can set up"
        )));
    }
    Ok(modules.flatten().filter(|modules| modules != driver))
}

/// Finds `driver` in lines like
/// `nvidia-driver-580, (kernel modules provided by linux-modules-nvidia-580-generic)`.
/// The inner value is `None` if the line names no modules.
fn parse_modules(output: &str, driver: &str) -> Option<Option<String>> {
    output.lines().find_map(|line| {
        let (package, modules) = match line.split_once(", (kernel modules provided by ") {
            Some((package, modules)) => (package, modules.strip_suffix(')')),
            None => (line.trim(), None),
        };
        (package == driver).then(|| {
            modules
                .filter(|modules| is_package_name(modules))
                .map(str::to_owned)
        })
    })
}

/// Reads the firmware variable: four bytes of attributes, then the value.
fn secure_boot(sys: &Path) -> bool {
    let variable = sys.join("firmware/efi/efivars/SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c");
    std::fs::read(variable).is_ok_and(|bytes| bytes.get(4) == Some(&1))
}

/// Whether Debian policy allows this name. It also keeps out options and the
/// separators of PackageKit's package IDs.
pub fn is_package_name(name: &str) -> bool {
    let allowed =
        |byte: &u8| byte.is_ascii_lowercase() || byte.is_ascii_digit() || b"+-.".contains(byte);
    (2..=128).contains(&name.len())
        && name.as_bytes()[0].is_ascii_alphanumeric()
        && name.as_bytes().iter().all(allowed)
}

async fn run(tool: &Path, arguments: &[&str]) -> Result<String> {
    let output = output(tool, arguments).await?;
    let errors = String::from_utf8_lossy(&output.stderr);
    if !errors.trim().is_empty() {
        tracing::debug!(tool = %tool.display(), output = errors.trim(), "messages of a tool");
    }
    if !output.status.success() {
        let reason = errors.lines().last().unwrap_or_default().trim();
        return Err(Error::Failed(format!(
            "{} failed ({}): {reason}",
            tool.display(),
            output.status
        )));
    }
    Ok(String::from_utf8_lossy(&output.stdout).into_owned())
}

/// Runs a program without a shell and without input.
pub async fn output(program: &Path, arguments: &[impl AsRef<OsStr>]) -> Result<Output> {
    let name = program.display();
    let output = Command::new(program)
        .args(arguments)
        .env("LC_ALL", "C.UTF-8")
        .stdin(Stdio::null())
        .kill_on_drop(true)
        .output();
    match tokio::time::timeout(TIMEOUT, output).await {
        Err(_) => Err(Error::Failed(format!("{name} took too long"))),
        Ok(Err(error)) if error.kind() == std::io::ErrorKind::NotFound => {
            Err(Error::NotAvailable(format!("{name} is not installed")))
        }
        Ok(Err(error)) => Err(Error::Failed(format!("cannot run {name}: {error}"))),
        Ok(Ok(output)) => Ok(output),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const DEVICES: &str = include_str!("../tests/data/ubuntu-drivers-devices.txt");

    #[test]
    fn reads_the_devices() {
        let drivers = parse_devices(DEVICES).unwrap();
        assert_eq!(drivers.len(), 11);
        assert_eq!(
            drivers[0],
            Driver {
                package: "nvidia-driver-620-open".into(),
                device: "AD102 [GeForce RTX 4090]".into(),
                vendor: "NVIDIA Corporation".into(),
                recommended: true,
                free: false,
                installed: false,
                builtin: false,
            }
        );
        let nouveau = drivers.last().unwrap();
        assert_eq!(nouveau.package, "xserver-xorg-video-nouveau");
        assert!(nouveau.free && nouveau.builtin && !nouveau.recommended);
        assert_eq!(
            drivers.iter().filter(|driver| driver.recommended).count(),
            1
        );
    }

    #[test]
    fn reads_plugins_and_nothing() {
        let drivers =
            parse_devices("== sl-modem ==\ndriver   : sl-modem-daemon - distro non-free\n\n");
        assert_eq!(drivers.unwrap()[0].device, "sl-modem");
        assert!(parse_devices("").unwrap().is_empty());
    }

    #[test]
    fn notices_errors_that_the_tool_reports_as_success() {
        let error = parse_devices("E:Could not open lock file").unwrap_err();
        assert!(error.message().contains("Could not open lock file"));
    }

    #[test]
    fn finds_the_kernel_modules() {
        let list = "nvidia-driver-580, (kernel modules provided by \
                    linux-modules-nvidia-580-generic)\nbroadcom-sta-dkms\n";
        assert_eq!(
            parse_modules(list, "nvidia-driver-580"),
            Some(Some("linux-modules-nvidia-580-generic".into()))
        );
        assert_eq!(parse_modules(list, "broadcom-sta-dkms"), Some(None));
        assert_eq!(parse_modules(list, "nvidia-driver-58"), None);
        assert_eq!(parse_modules("", "nvidia-driver-580"), None);
    }

    #[test]
    fn checks_package_names() {
        for good in ["nvidia-driver-580", "g++-15", "libc6"] {
            assert!(is_package_name(good), "{good}");
        }
        for bad in ["", "a", "-y", "a;1;amd64;", "../x", "Name", "a b", "ä1"] {
            assert!(!is_package_name(bad), "{bad}");
        }
    }
}
