//! Access to the top level of the Btrfs file system, where the subvolumes are.

use std::fs::{File, Permissions};
use std::os::unix::fs::PermissionsExt;
use std::path::{Path, PathBuf};

use nexus_core::{Error, Result};
use rustix::mount::{MountFlags, UnmountFlags, mount, unmount};

use crate::host::Host;
use crate::layout::Layout;
use crate::{ROOT, SNAPSHOTS, btrfs};

/// The top level, mounted for one operation. Only one process has it at a time.
///
/// The systemd units have their own mount namespace, so the rest of the system
/// does not see the mount.
#[derive(Debug)]
pub struct Top {
    path: PathBuf,
    // Fields drop in this order, so the next process finds the folder free.
    _mount: Mounted,
    _lock: File,
}

#[derive(Debug)]
struct Mounted(PathBuf);

impl Drop for Mounted {
    fn drop(&mut self) {
        if let Err(error) = unmount(&self.0, UnmountFlags::empty()) {
            tracing::warn!(%error, "unmounting later");
            let _ = unmount(&self.0, UnmountFlags::DETACH);
        }
    }
}

impl Top {
    pub fn open(host: &Host, layout: &Layout) -> Result<Self> {
        let path = host.runtime.join("top");
        std::fs::create_dir_all(&path)?;
        let lock = File::create(host.runtime.join("lock"))?;
        lock.lock()?;
        // Old versions of programs with extra rights are in the snapshots.
        // Nobody may start them from here.
        let flags = MountFlags::NOSUID | MountFlags::NODEV | MountFlags::NOEXEC;
        mount(&layout.device, &path, "btrfs", flags, c"subvolid=5").map_err(|error| {
            Error::Failed(format!("cannot mount {}: {error}", layout.device.display()))
        })?;
        let mounted = Mounted(path.clone());
        let snapshots = path.join(SNAPSHOTS);
        if !snapshots.exists() {
            btrfs::create(&snapshots)?;
            std::fs::set_permissions(&snapshots, Permissions::from_mode(0o700))?;
        }
        Ok(Self {
            path,
            _mount: mounted,
            _lock: lock,
        })
    }

    /// The system that the next start uses.
    pub fn root(&self) -> PathBuf {
        self.path.join(ROOT)
    }

    pub fn snapshots(&self) -> PathBuf {
        self.path.join(SNAPSHOTS)
    }

    pub fn path(&self) -> &Path {
        &self.path
    }

    /// Writes everything to the disk.
    pub fn sync(&self) -> Result<()> {
        let folder = File::open(&self.path)?;
        Ok(rustix::fs::syncfs(folder).map_err(std::io::Error::from)?)
    }
}
