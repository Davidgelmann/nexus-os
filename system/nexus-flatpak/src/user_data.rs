//! Removes the data that an application keeps for the person.

use std::ffi::OsStr;
use std::fs::{File, OpenOptions};
use std::io::ErrorKind;
use std::os::fd::AsRawFd;
use std::os::unix::fs::OpenOptionsExt;
use std::path::{Path, PathBuf};

use nexus_core::{Error, Result};

use crate::refs;

/// Removes `<home>/.var/app/<id>` and nothing else. Data that does not exist is
/// fine.
///
/// Each folder is opened relative to the one before and never through a symbolic
/// link, so replacing a folder meanwhile cannot send the removal elsewhere.
pub fn remove(home: &Path, id: &str) -> Result<()> {
    let Some(app) = find(home, id)? else {
        return Ok(());
    };
    // Links inside are removed, not followed.
    std::fs::remove_dir_all(child(&app, id))
        .map_err(|error| Error::Failed(format!("cannot remove the data of {id}: {error}")))
}

/// Fails if [`remove`] would refuse the folder, for example because of a link.
pub fn check(home: &Path, id: &str) -> Result<()> {
    find(home, id).map(drop)
}

/// The folder that holds the data folder, or `None` without data.
fn find(home: &Path, id: &str) -> Result<Option<File>> {
    refs::check_id(id)?;
    if !home.is_absolute() {
        return Err(Error::Failed("the home folder is unknown".into()));
    }
    let home = open_folder(home, false)?;
    let Some(var) = open_child(&home, ".var")? else {
        return Ok(None);
    };
    let Some(app) = open_child(&var, "app")? else {
        return Ok(None);
    };
    // Opening it checks that it is a real folder.
    Ok(open_child(&app, id)?.map(|_| app))
}

fn child(folder: &File, name: impl AsRef<OsStr>) -> PathBuf {
    // This link always leads to the open folder, whatever happens to its path.
    Path::new("/proc/self/fd")
        .join(folder.as_raw_fd().to_string())
        .join(name.as_ref())
}

fn open_child(folder: &File, name: &str) -> Result<Option<File>> {
    match open_folder(&child(folder, name), true) {
        Ok(folder) => Ok(Some(folder)),
        Err(error) if error.kind() == ErrorKind::NotFound => Ok(None),
        Err(error) => Err(Error::Failed(format!(
            "{name} is not a folder that can be used safely: {error}"
        ))),
    }
}

fn open_folder(path: &Path, refuse_links: bool) -> std::io::Result<File> {
    let links = if refuse_links { libc::O_NOFOLLOW } else { 0 };
    OpenOptions::new()
        .read(true)
        .custom_flags(libc::O_DIRECTORY | links)
        .open(path)
}

#[cfg(test)]
mod tests {
    use std::fs;
    use std::os::unix::fs::symlink;

    use super::*;

    const ID: &str = "org.example.App";

    struct Home(tempfile::TempDir);

    impl Home {
        fn new() -> Self {
            Self(tempfile::tempdir().unwrap())
        }

        fn path(&self, path: &str) -> PathBuf {
            self.0.path().join(path)
        }

        fn write(&self, path: &str) {
            let path = self.path(path);
            fs::create_dir_all(path.parent().unwrap()).unwrap();
            fs::write(path, "content").unwrap();
        }
    }

    #[test]
    fn removes_only_the_folder_of_the_application() {
        let home = Home::new();
        home.write(".var/app/org.example.App/data/file");
        home.write(".var/app/org.example.App/.hidden");
        home.write(".var/app/org.example.App2/file");
        home.write("Documents/file");
        remove(home.0.path(), ID).unwrap();
        assert!(!home.path(".var/app/org.example.App").exists());
        assert!(home.path(".var/app/org.example.App2/file").exists());
        assert!(home.path("Documents/file").exists());
    }

    #[test]
    fn missing_data_is_fine() {
        let home = Home::new();
        remove(home.0.path(), ID).unwrap();
        fs::create_dir_all(home.path(".var/app")).unwrap();
        remove(home.0.path(), ID).unwrap();
    }

    #[test]
    fn refuses_ids_that_are_paths() {
        let home = Home::new();
        home.write(".var/app/org.example.App/file");
        home.write("Documents/file");
        for id in [
            "",
            ".",
            "..",
            "../..",
            "/",
            "org.example.App/..",
            "org.example.App/../../../Documents",
            "../../Documents",
        ] {
            assert!(
                matches!(remove(home.0.path(), id), Err(Error::InvalidArgument(_))),
                "{id:?}"
            );
        }
        assert!(remove(Path::new("relative"), ID).is_err());
        assert!(home.path(".var/app/org.example.App/file").exists());
        assert!(home.path("Documents/file").exists());
    }

    #[test]
    fn keeps_what_links_inside_point_to() {
        let home = Home::new();
        home.write("Documents/file");
        home.write(".var/app/org.example.App/file");
        symlink(
            home.path("Documents"),
            home.path(".var/app/org.example.App/link"),
        )
        .unwrap();
        remove(home.0.path(), ID).unwrap();
        assert!(!home.path(".var/app/org.example.App").exists());
        assert!(home.path("Documents/file").exists());
    }

    #[test]
    fn refuses_links_on_the_way() {
        for link in [".var", ".var/app", ".var/app/org.example.App"] {
            let home = Home::new();
            home.write("target/app/org.example.App/file");
            home.write("target/org.example.App/file");
            home.write("target/file");
            let path = home.path(link);
            fs::create_dir_all(path.parent().unwrap()).unwrap();
            symlink(home.path("target"), &path).unwrap();
            assert!(check(home.0.path(), ID).is_err(), "{link}");
            assert!(remove(home.0.path(), ID).is_err(), "{link}");
            assert!(home.path("target/app/org.example.App/file").exists());
            assert!(home.path("target/org.example.App/file").exists());
            assert!(home.path("target/file").exists());
        }
    }

    #[test]
    fn refuses_a_file_in_place_of_the_folder() {
        let home = Home::new();
        home.write(".var/app/org.example.App");
        assert!(remove(home.0.path(), ID).is_err());
        assert!(home.path(".var/app/org.example.App").exists());
    }
}
