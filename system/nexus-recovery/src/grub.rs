//! The GRUB menu of the snapshots. It lies beside them and not in `@`, so it is
//! right for every `@`, and a new snapshot needs no `update-grub`. The script
//! `15_nexus-recovery` includes it in the main menu.

use std::cmp::Ordering;
use std::path::Path;

use crate::SNAPSHOTS;
use crate::snapshot::{Kind, Snapshot, display_time};

/// File in the snapshots folder.
pub const MENU: &str = "grub.cfg";

/// The version of the kernel to start a system with: the one that is known to
/// have worked, or the newest. Only kernels with their initial RAM disk count.
pub fn kernel(boot: &Path, preferred: &str) -> Option<String> {
    let mut versions: Vec<String> = std::fs::read_dir(boot)
        .ok()?
        .filter_map(|entry| {
            let name = entry.ok()?.file_name().into_string().ok()?;
            let version = name.strip_prefix("vmlinuz-")?;
            let usable =
                is_version(version) && boot.join(format!("initrd.img-{version}")).is_file();
            usable.then(|| version.to_owned())
        })
        .collect();
    versions.sort_by(|a, b| compare_versions(a, b));
    versions
        .iter()
        .find(|version| *version == preferred)
        .or(versions.last())
        .cloned()
}

/// The names end up in the menu, where other characters could be commands.
fn is_version(text: &str) -> bool {
    !text.is_empty()
        && text
            .bytes()
            .all(|byte| byte.is_ascii_alphanumeric() || b".+-_~".contains(&byte))
}

/// Compares numbers by value, so that 7.0.0-100 is newer than 7.0.0-56.
fn compare_versions(a: &str, b: &str) -> Ordering {
    let parts = |text: &str| -> Vec<(u64, String)> {
        text.split(['.', '-', '+', '_', '~'])
            .map(|part| (part.parse().unwrap_or(0), part.to_owned()))
            .collect()
    };
    parts(a).cmp(&parts(b))
}

/// The whole menu file. `uuid` is that of the file system.
pub fn menu(uuid: &str, folder: &Path, snapshots: &[Snapshot]) -> String {
    let mut menu = String::from("# Written by nexus-recoveryd. Changes are lost.\n");
    for snapshot in snapshots {
        let id = &snapshot.id;
        let boot = folder.join(id.as_str()).join("boot");
        let Some(kernel) = kernel(&boot, &snapshot.kernel) else {
            continue;
        };
        let reason = match snapshot.kind {
            Kind::Manual => "made by you",
            Kind::Update => "before an update",
            Kind::BeforeRestore => "before a restore",
        };
        let mut title = format!("{}, {reason}", display_time(snapshot.created));
        let description = plain(&snapshot.description);
        if !description.is_empty() {
            title = format!("{title}: {description}");
        }
        let path = format!("/{SNAPSHOTS}/{id}");
        // The snapshot is read-only. systemd puts a temporary layer above it,
        // so the system can work normally and changes vanish at the restart.
        // The script sets $nexus_cmdline to the options of the normal entries.
        menu += &format!(
            "menuentry '{title}' --class gnu-linux --class os --id 'nexus-{id}' {{\n\
             \tload_video\n\
             \tinsmod gzio\n\
             \techo 'Starting the snapshot {id} ...'\n\
             \tlinux {path}/boot/vmlinuz-{kernel} root=UUID={uuid} ro $nexus_cmdline rootflags=subvol={path} systemd.volatile=overlay nexus.snapshot={id}\n\
             \tinitrd {path}/boot/initrd.img-{kernel}\n\
             }}\n"
        );
    }
    menu
}

/// Keeps letters, digits and harmless signs. Quotes, `$` and `\` would have a
/// meaning for GRUB.
fn plain(text: &str) -> String {
    text.chars()
        .map(|letter| match letter {
            _ if letter.is_alphanumeric() => letter,
            ' ' | '.' | ',' | ':' | '-' | '_' | '+' | '(' | ')' | '/' => letter,
            _ => ' ',
        })
        .collect::<String>()
        .trim()
        .to_owned()
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::snapshot::Id;

    fn boot(files: &[&str]) -> tempfile::TempDir {
        let folder = tempfile::tempdir().unwrap();
        for file in files {
            std::fs::write(folder.path().join(file), "").unwrap();
        }
        folder
    }

    #[test]
    fn prefers_the_kernel_that_worked() {
        let folder = boot(&[
            "vmlinuz-7.0.0-56-generic",
            "initrd.img-7.0.0-56-generic",
            "vmlinuz-7.0.0-100-generic",
            "initrd.img-7.0.0-100-generic",
            "vmlinuz-7.0.0-101-generic",
            "vmlinuz-9 $(reboot)",
            "initrd.img-9 $(reboot)",
        ]);
        let choose = |preferred| kernel(folder.path(), preferred);
        assert_eq!(
            choose("7.0.0-56-generic").as_deref(),
            Some("7.0.0-56-generic")
        );
        // The newest without an initial RAM disk does not count.
        assert_eq!(
            choose("7.0.0-101-generic").as_deref(),
            Some("7.0.0-100-generic")
        );
        assert_eq!(kernel(boot(&[]).path(), ""), None);
        assert_eq!(kernel(Path::new("/nonexistent"), ""), None);
    }

    #[test]
    fn the_menu_is_valid_and_cannot_be_injected() {
        let folder = tempfile::tempdir().unwrap();
        let id = Id::parse("20261223-231501").unwrap();
        let boot = folder.path().join(id.as_str()).join("boot");
        std::fs::create_dir_all(&boot).unwrap();
        for file in ["vmlinuz-7.0.0-56-generic", "initrd.img-7.0.0-56-generic"] {
            std::fs::write(boot.join(file), "").unwrap();
        }
        let snapshot = |id: Id, description: &str| Snapshot {
            id,
            created: 1_798_067_701,
            kind: Kind::Manual,
            description: description.into(),
            kernel: String::new(),
            restore: None,
        };
        let text = menu(
            "5f1a2b3c-0000-4000-8000-000000000001",
            folder.path(),
            &[
                snapshot(id, "Größe' { reboot } \"$x\" \\"),
                // Without a kernel there is nothing to start.
                snapshot(Id::parse("20261223-231502").unwrap(), ""),
            ],
        );
        assert!(text.contains("menuentry '2026-12-23 23:15 UTC, made by you: Größe    reboot"));
        assert!(text.contains("rootflags=subvol=/@nexus-snapshots/20261223-231501 "));
        assert_eq!(text.matches("menuentry").count(), 1);
        assert_eq!(text.matches('\'').count(), 6);

        let path = folder.path().join("grub.cfg");
        std::fs::write(&path, &text).unwrap();
        let status = std::process::Command::new("grub-script-check")
            .arg(&path)
            .status()
            .expect("grub-script-check is missing (package grub-common)");
        assert!(status.success(), "{text}");
    }
}
