//! Places of subvolumes inside `@`, such as `/var/lib/machines`.
//!
//! A snapshot does not contain them. In their place Btrfs shows an empty folder
//! that is not stored anywhere and that nobody can write to.

use std::fs::{DirBuilder, Metadata, Permissions};
use std::os::unix::fs::{DirBuilderExt, MetadataExt, PermissionsExt, chown};
use std::path::Path;

use nexus_core::Result;

/// The inode number of such a place. No real folder has it.
const PLACE: u64 = 2;

/// Puts a normal empty folder in each such place below `copy`. Owner and mode
/// are those of the same folder in `system`, which may still have the
/// subvolume, because Btrfs does not keep them in the snapshot.
pub fn replace(copy: &Path, system: &Path) -> Result<()> {
    let mut folders = vec![copy.to_owned()];
    while let Some(folder) = folders.pop() {
        for entry in std::fs::read_dir(&folder)? {
            let entry = entry?;
            if !entry.file_type()?.is_dir() {
                continue;
            }
            let path = entry.path();
            let place = std::fs::symlink_metadata(&path)?;
            if place.ino() != PLACE {
                folders.push(path);
                continue;
            }
            let original = path
                .strip_prefix(copy)
                .ok()
                .and_then(|inside| std::fs::symlink_metadata(system.join(inside)).ok())
                .filter(Metadata::is_dir)
                .unwrap_or(place);
            std::fs::remove_dir(&path)?;
            DirBuilder::new().mode(0o700).create(&path)?;
            chown(&path, Some(original.uid()), Some(original.gid()))?;
            // The sandbox does not allow the set-user and set-group bits.
            std::fs::set_permissions(&path, Permissions::from_mode(original.mode() & 0o1777))?;
            tracing::info!(path = %path.display(), "made a folder in place of a subvolume");
        }
    }
    Ok(())
}
