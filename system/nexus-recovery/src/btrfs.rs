//! The few `btrfs` commands that the service needs. Paths are always absolute,
//! so none can look like an option.

use std::ffi::OsStr;
use std::path::Path;
use std::process::{Command, Stdio};

use nexus_core::{Error, Result};

fn run<const N: usize>(arguments: [&OsStr; N]) -> Result<String> {
    let output = Command::new("btrfs")
        .args(arguments)
        .env_clear()
        // The messages are parsed, and the program must be the system's own.
        .env("LC_ALL", "C")
        .env("PATH", "/usr/sbin:/usr/bin:/sbin:/bin")
        .stdin(Stdio::null())
        .output()
        .map_err(|error| match error.kind() {
            std::io::ErrorKind::NotFound => {
                Error::NotAvailable("the program btrfs is missing (package btrfs-progs)".into())
            }
            _ => Error::Failed(format!("cannot start btrfs: {error}")),
        })?;
    if output.status.success() {
        return Ok(String::from_utf8_lossy(&output.stdout).into_owned());
    }
    let message = String::from_utf8_lossy(&output.stderr);
    Err(Error::Failed(format!("btrfs: {}", message.trim())))
}

pub fn check_program() -> Result<()> {
    run(["--version".as_ref()]).map(drop)
}

pub fn create(path: &Path) -> Result<()> {
    run(["subvolume".as_ref(), "create".as_ref(), path.as_ref()]).map(drop)
}

pub fn snapshot(source: &Path, target: &Path, read_only: bool) -> Result<()> {
    if read_only {
        run([
            "subvolume".as_ref(),
            "snapshot".as_ref(),
            "-r".as_ref(),
            source.as_ref(),
            target.as_ref(),
        ])
    } else {
        run([
            "subvolume".as_ref(),
            "snapshot".as_ref(),
            source.as_ref(),
            target.as_ref(),
        ])
    }
    .map(drop)
}

/// Deletes a subvolume and those inside it, for example the ones that systemd
/// makes for `/var/tmp`. Returns when the deletion is safely on the disk. The
/// kernel frees the space in the background.
pub fn delete(path: &Path) -> Result<()> {
    run([
        "subvolume".as_ref(),
        "delete".as_ref(),
        "--recursive".as_ref(),
        "--commit-after".as_ref(),
        path.as_ref(),
    ])
    .map(drop)
}

/// Waits until the space of deleted subvolumes is free.
pub fn wait_for_space(path: &Path) -> Result<()> {
    run(["subvolume".as_ref(), "sync".as_ref(), path.as_ref()]).map(drop)
}

pub fn set_read_only(path: &Path, read_only: bool) -> Result<()> {
    run([
        "property".as_ref(),
        "set".as_ref(),
        "-ts".as_ref(),
        path.as_ref(),
        "ro".as_ref(),
        if read_only { "true" } else { "false" }.as_ref(),
    ])
    .map(drop)
}

/// The UUID of a subvolume. It stays the same when the subvolume is renamed.
pub fn subvolume_uuid(path: &Path) -> Result<String> {
    let text = run(["subvolume".as_ref(), "show".as_ref(), path.as_ref()])?;
    find_field(&text, "UUID:")
        .map(str::to_owned)
        .ok_or_else(|| Error::Failed("btrfs did not show the subvolume's UUID".into()))
}

/// The UUID of the file system that is mounted at `path`.
pub fn file_system_uuid(path: &Path) -> Result<String> {
    let text = run(["filesystem".as_ref(), "show".as_ref(), path.as_ref()])?;
    text.split_once("uuid: ")
        .and_then(|(_, rest)| rest.split_whitespace().next())
        .filter(|uuid| crate::layout::is_uuid(uuid))
        .map(str::to_owned)
        .ok_or_else(|| Error::Failed("btrfs did not show the file system's UUID".into()))
}

fn find_field<'a>(text: &'a str, name: &str) -> Option<&'a str> {
    text.lines()
        .find_map(|line| line.trim_start().strip_prefix(name))
        .map(str::trim)
        .filter(|value| crate::layout::is_uuid(value))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn finds_the_own_uuid_and_not_that_of_the_parent() {
        let text = "@\n\tName: \t\t\t@\n\tUUID: \t\t\t5f1a2b3c-0000-4000-8000-000000000001\n\tParent UUID: \t\t5f1a2b3c-0000-4000-8000-000000000002\n";
        assert_eq!(
            find_field(text, "UUID:"),
            Some("5f1a2b3c-0000-4000-8000-000000000001")
        );
        assert_eq!(find_field("\tParent UUID: x", "UUID:"), None);
    }
}
