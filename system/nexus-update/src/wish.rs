//! What the user wants: that the updates install during the next restart.
//!
//! PackageKit loses the prepared updates with every change of the package
//! lists. The wish has to outlast that, and also the end of this service, so it
//! is a file in the user's state folder.

use std::path::{Path, PathBuf};
use std::sync::{Mutex, MutexGuard, PoisonError};
use std::{env, fs, io};

const FILE: &str = "keep-offline-updates";

#[derive(Debug)]
pub struct Wish {
    /// Exists while the wish does. `None` without a home folder.
    file: Option<PathBuf>,
    kept: Mutex<bool>,
}

impl Wish {
    /// Reads the wish. It is fulfilled if PackageKit wrote `results`, the
    /// report of an installation during a start, after the wish was made.
    pub fn load(folder: Option<&Path>, results: &Path) -> Self {
        let file = folder.map(|folder| folder.join(FILE));
        let modified = |path: &Path| fs::metadata(path).and_then(|data| data.modified()).ok();
        let made = file.as_deref().and_then(modified);
        let fulfilled = made.is_some() && modified(results) > made;
        let wish = Self {
            file,
            kept: Mutex::new(made.is_some()),
        };
        if fulfilled {
            tracing::info!("the prepared updates were installed during the start");
            wish.set(false);
        }
        wish
    }

    pub fn get(&self) -> bool {
        *self.lock()
    }

    /// Changes the wish and returns what it was.
    pub fn set(&self, keep: bool) -> bool {
        // The lock also orders the changes of the file.
        let mut kept = self.lock();
        let before = std::mem::replace(&mut *kept, keep);
        if before != keep
            && let Err(error) = self.store(keep)
        {
            tracing::warn!(%error, "cannot save whether updates install during the restart");
        }
        before
    }

    fn store(&self, keep: bool) -> io::Result<()> {
        let Some(file) = &self.file else {
            return Ok(());
        };
        if keep {
            if let Some(folder) = file.parent() {
                fs::create_dir_all(folder)?;
            }
            // Writes even if the file exists, because its time counts.
            return fs::write(file, "1\n");
        }
        match fs::remove_file(file) {
            Err(error) if error.kind() != io::ErrorKind::NotFound => Err(error),
            _ => Ok(()),
        }
    }

    fn lock(&self) -> MutexGuard<'_, bool> {
        self.kept.lock().unwrap_or_else(PoisonError::into_inner)
    }
}

/// The folder of NEXUS for the state of this user, by the XDG rules.
pub fn state_folder() -> Option<PathBuf> {
    folder_from(
        env::var_os("XDG_STATE_HOME").map(PathBuf::from),
        env::var_os("HOME").map(PathBuf::from),
    )
}

fn folder_from(state: Option<PathBuf>, home: Option<PathBuf>) -> Option<PathBuf> {
    state
        // The rules say to ignore relative paths.
        .filter(|path| path.is_absolute())
        .or_else(|| {
            home.filter(|path| path.is_absolute())
                .map(|home| home.join(".local/state"))
        })
        .map(|folder| folder.join("nexus-os"))
}

#[cfg(test)]
mod tests {
    use std::time::Duration;

    use super::*;

    #[test]
    fn finds_the_folder() {
        let path = |text: &str| Some(PathBuf::from(text));
        assert_eq!(folder_from(path("/s"), path("/h")), path("/s/nexus-os"));
        let fallback = path("/h/.local/state/nexus-os");
        assert_eq!(folder_from(path("relative"), path("/h")), fallback);
        assert_eq!(folder_from(path(""), path("/h")), fallback);
        assert_eq!(folder_from(None, None), None);
    }

    #[test]
    fn outlasts_the_service_until_it_is_fulfilled() {
        let root = tempfile::tempdir().unwrap();
        let folder = root.path().join("state/nexus-os");
        let results = root.path().join("results");
        let load = || Wish::load(Some(&folder), &results);
        assert!(!load().get());
        assert!(!load().set(true));
        assert!(load().get());

        // The report of an older update does not count.
        let made = fs::metadata(folder.join(FILE)).unwrap().modified().unwrap();
        let report = |time| {
            let file = fs::File::create(&results).unwrap();
            file.set_modified(time).unwrap();
        };
        report(made - Duration::from_secs(60));
        assert!(load().get());
        report(made + Duration::from_secs(60));
        assert!(!load().get());
        assert!(!folder.join(FILE).exists());

        fs::remove_file(&results).unwrap();
        load().set(true);
        assert!(load().set(false));
        assert!(!folder.join(FILE).exists());
    }
}
