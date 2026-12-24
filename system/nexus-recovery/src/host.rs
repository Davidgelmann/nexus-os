//! Where the service finds the facts about the computer. Tests point these
//! paths at an image file instead.

use std::path::{Path, PathBuf};

use nexus_core::Result;

#[derive(Clone, Debug)]
pub struct Host {
    /// Where the running system is mounted.
    pub root: PathBuf,
    pub mountinfo: PathBuf,
    pub swaps: PathBuf,
    pub cmdline: PathBuf,
    pub boot_id: PathBuf,
    /// Maps file system IDs to devices.
    pub by_uuid: PathBuf,
    /// Private to root and empty after every restart.
    pub runtime: PathBuf,
    /// Release of the running kernel.
    pub kernel: String,
}

impl Host {
    /// The computer that this program runs on.
    pub fn system() -> Self {
        Self {
            root: "/".into(),
            mountinfo: "/proc/self/mountinfo".into(),
            swaps: "/proc/swaps".into(),
            cmdline: "/proc/cmdline".into(),
            boot_id: "/proc/sys/kernel/random/boot_id".into(),
            by_uuid: "/dev/disk/by-uuid".into(),
            runtime: "/run/nexus-recovery".into(),
            kernel: rustix::system::uname()
                .release()
                .to_string_lossy()
                .into_owned(),
        }
    }

    /// `path` inside the running system.
    pub fn inside(&self, path: &str) -> PathBuf {
        self.root.join(path.trim_start_matches('/'))
    }

    /// Changes with every start of the computer.
    pub fn read_boot_id(&self) -> Result<String> {
        Ok(std::fs::read_to_string(&self.boot_id)?.trim().to_owned())
    }

    /// Exists while a restore waits for the restart. The APT hook looks for it.
    pub fn pending_flag(&self) -> PathBuf {
        self.runtime.join("restore-pending")
    }

    pub fn config(&self) -> PathBuf {
        self.inside("etc/nexus/recovery.conf")
    }
}

/// Reads a text file. A missing one is empty.
pub fn read_optional(path: &Path) -> String {
    std::fs::read_to_string(path).unwrap_or_default()
}
