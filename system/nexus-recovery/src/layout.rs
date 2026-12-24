//! Checks that the disk has the one layout that a restore is safe with.

use std::path::{Path, PathBuf};

use crate::host::{Host, read_optional};
use crate::snapshot::Id;
use crate::{ROOT, SNAPSHOTS};

/// What is mounted as the running system.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Running {
    /// The subvolume `@`, as always.
    System,
    /// The system that a requested restore has already moved aside.
    Replaced,
    /// A snapshot chosen in the GRUB menu.
    Snapshot(Id),
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Layout {
    /// The block device with the Btrfs file system.
    pub device: PathBuf,
    pub running: Running,
}

/// One line of `/proc/self/mountinfo`.
#[derive(Debug, PartialEq, Eq)]
struct Mount {
    /// The part of the file system that is mounted. For Btrfs it starts with
    /// the subvolume's present name.
    root: String,
    point: PathBuf,
    kind: String,
    source: String,
}

/// Explains in one sentence why the layout is not supported, for the user.
pub fn detect(host: &Host) -> Result<Layout, String> {
    let mountinfo = std::fs::read_to_string(&host.mountinfo)
        .map_err(|error| format!("The mounted file systems cannot be read: {error}."))?;
    let mounts: Vec<_> = mountinfo.lines().filter_map(parse_mount).collect();
    // Later mounts cover earlier ones.
    let root = mounts
        .iter()
        .rfind(|mount| mount.point == host.root)
        .ok_or("The system's file system was not found.")?;
    let cmdline = read_optional(&host.cmdline);

    if let Some(id) = kernel_option(&cmdline, "nexus.snapshot") {
        return booted_snapshot(host, root, &cmdline, id);
    }
    if root.kind != "btrfs" {
        return Err(format!(
            "The system is on {}. Snapshots need Btrfs.",
            root.kind
        ));
    }
    let running = if root.root == format!("/{ROOT}") {
        Running::System
    } else if snapshot_in(&root.root).is_some() {
        Running::Replaced
    } else {
        return Err(format!(
            "The system is in the Btrfs subvolume {}, not in {ROOT}.",
            root.root
        ));
    };
    let separate = |path: &str| {
        let inside = format!("{}{path}", root.root);
        mounts
            .iter()
            .any(|mount| mount.point == host.inside(path) && mount.root != inside)
    };
    if separate("/boot") {
        return Err("The folder /boot is on a separate partition, so snapshots would not contain the kernel.".into());
    }
    if !separate("/home") {
        return Err(
            "Personal files are not in a separate subvolume, so a restore would change them."
                .into(),
        );
    }
    // A number instead of the name would start the old system after a restore.
    let flags = kernel_option(&cmdline, "rootflags").unwrap_or_default();
    if !selects_root(flags) {
        return Err(format!(
            "The kernel is not started with rootflags=subvol={ROOT}."
        ));
    }
    let fstab = read_optional(&host.inside("etc/fstab"));
    if !fstab_selects_root(&fstab) {
        return Err(format!("/etc/fstab does not mount / with subvol={ROOT}."));
    }
    if swap_in_system(&read_optional(&host.swaps), &mounts, &host.root) {
        return Err("The swap file is in the system's subvolume. Btrfs cannot make a snapshot of an active swap file.".into());
    }
    Ok(Layout {
        device: PathBuf::from(&root.source),
        running,
    })
}

/// A snapshot from the GRUB menu normally runs below an overlay, which hides
/// the Btrfs mount. The kernel command line, which the menu wrote, names both.
fn booted_snapshot(host: &Host, root: &Mount, cmdline: &str, id: &str) -> Result<Layout, String> {
    let id = Id::parse(id).map_err(|_| "The started snapshot has an invalid ID.".to_owned())?;
    let device = if root.kind == "btrfs" {
        PathBuf::from(&root.source)
    } else {
        kernel_option(cmdline, "root")
            .and_then(|device| device.strip_prefix("UUID="))
            .filter(|uuid| is_uuid(uuid))
            .map(|uuid| host.by_uuid.join(uuid))
            .ok_or("The disk of the started snapshot was not found.")?
    };
    Ok(Layout {
        device,
        running: Running::Snapshot(id),
    })
}

pub fn is_uuid(text: &str) -> bool {
    text.len() == 36
        && text
            .bytes()
            .all(|byte| byte == b'-' || byte.is_ascii_hexdigit())
}

fn snapshot_in(root: &str) -> Option<Id> {
    let name = root.strip_prefix('/')?.strip_prefix(SNAPSHOTS)?;
    Id::parse(name.strip_prefix('/')?).ok()
}

/// The last value of a `key=value` kernel option, which is the one that counts.
fn kernel_option<'a>(cmdline: &'a str, key: &str) -> Option<&'a str> {
    cmdline
        .split_ascii_whitespace()
        .filter_map(|option| option.strip_prefix(key)?.strip_prefix('='))
        .next_back()
}

fn selects_root(options: &str) -> bool {
    let mut options = options.split(',');
    let mut named = false;
    options.all(|option| {
        named |= option
            .strip_prefix("subvol=")
            .is_some_and(|name| name.trim_start_matches('/') == ROOT);
        !option.starts_with("subvolid=")
    }) && named
}

pub fn fstab_selects_root(fstab: &str) -> bool {
    fstab
        .lines()
        .map(|line| line.split_whitespace().collect::<Vec<_>>())
        .filter(|fields| fields.len() >= 4 && !fields[0].starts_with('#') && fields[1] == "/")
        .all(|fields| selects_root(fields[3]))
}

fn swap_in_system(swaps: &str, mounts: &[Mount], root: &Path) -> bool {
    swaps.lines().skip(1).any(|line| {
        let mut fields = line.split_whitespace();
        let (Some(path), Some("file")) = (fields.next(), fields.next()) else {
            return false;
        };
        let path = PathBuf::from(unescape(path));
        mounts
            .iter()
            .filter(|mount| path.starts_with(&mount.point))
            .max_by_key(|mount| mount.point.components().count())
            .is_some_and(|mount| mount.point == root)
    })
}

fn parse_mount(line: &str) -> Option<Mount> {
    // 36 35 0:32 /@ / rw,relatime shared:1 - btrfs /dev/sda2 rw,subvolid=256
    let (left, right) = line.split_once(" - ")?;
    let mut left = left.split(' ').skip(3);
    let mut right = right.split(' ');
    Some(Mount {
        root: unescape(left.next()?),
        point: unescape(left.next()?).into(),
        kind: right.next()?.to_owned(),
        source: unescape(right.next()?),
    })
}

/// The kernel writes spaces and some other characters as `\040`.
fn unescape(text: &str) -> String {
    let mut bytes = Vec::with_capacity(text.len());
    let mut rest = text.as_bytes();
    while let Some((&first, tail)) = rest.split_first() {
        let code = (first == b'\\')
            .then(|| tail.get(..3))
            .flatten()
            .and_then(|digits| std::str::from_utf8(digits).ok())
            .and_then(|digits| u8::from_str_radix(digits, 8).ok());
        match code {
            Some(code) => {
                bytes.push(code);
                rest = &tail[3..];
            }
            None => {
                bytes.push(first);
                rest = tail;
            }
        }
    }
    String::from_utf8_lossy(&bytes).into_owned()
}

#[cfg(test)]
mod tests {
    use super::*;

    const ROOT_LINE: &str = "30 1 0:26 /@ / rw,relatime shared:1 - btrfs /dev/vda2 rw,subvol=/@";
    const HOME_LINE: &str = "40 30 0:26 /@home /home rw shared:2 - btrfs /dev/vda2 rw";
    const CMDLINE: &str = "BOOT_IMAGE=/@/boot/vmlinuz root=UUID=x ro rootflags=subvol=@ quiet";
    const FSTAB: &str = "# comment / x\nUUID=x / btrfs defaults,subvol=@ 0 0\n";

    struct Case {
        mountinfo: String,
        cmdline: String,
        fstab: String,
        swaps: String,
    }

    impl Case {
        fn good() -> Self {
            Self {
                mountinfo: format!("{ROOT_LINE}\n{HOME_LINE}\n"),
                cmdline: CMDLINE.into(),
                fstab: FSTAB.into(),
                swaps: "Filename Type Size Used Priority\n".into(),
            }
        }

        fn detect(&self) -> Result<Layout, String> {
            let folder = tempfile::tempdir().unwrap();
            let path = |name: &str| folder.path().join(name);
            // The mount table names "/", so only fstab lives below another root.
            let root = path("root");
            std::fs::create_dir_all(root.join("etc")).unwrap();
            std::fs::write(root.join("etc/fstab"), &self.fstab).unwrap();
            let shown = root.to_str().unwrap();
            let mountinfo = self
                .mountinfo
                .replace(" / rw", &format!(" {shown} rw"))
                .replace(" /home ", &format!(" {shown}/home "))
                .replace(" /boot ", &format!(" {shown}/boot "))
                .replace(" /swap ", &format!(" {shown}/swap "));
            std::fs::write(path("mountinfo"), mountinfo).unwrap();
            std::fs::write(path("cmdline"), &self.cmdline).unwrap();
            std::fs::write(path("swaps"), self.swaps.replace("ROOT", shown)).unwrap();
            detect(&Host {
                root,
                mountinfo: path("mountinfo"),
                swaps: path("swaps"),
                cmdline: path("cmdline"),
                by_uuid: "/dev/disk/by-uuid".into(),
                ..Host::system()
            })
        }

        #[track_caller]
        fn refused(&self, reason: &str) {
            let error = self.detect().unwrap_err();
            assert!(error.contains(reason), "{error}");
        }
    }

    #[test]
    fn accepts_the_layout_of_the_installer() {
        let layout = Case::good().detect().unwrap();
        assert_eq!(layout.device, Path::new("/dev/vda2"));
        assert_eq!(layout.running, Running::System);
    }

    #[test]
    fn knows_a_replaced_system() {
        let mut case = Case::good();
        case.mountinfo = case
            .mountinfo
            .replace(" /@ ", " /@nexus-snapshots/20261223-231501 ");
        assert_eq!(case.detect().unwrap().running, Running::Replaced);
    }

    #[test]
    fn knows_a_started_snapshot_below_an_overlay() {
        let uuid = "5f1a2b3c-0000-4000-8000-000000000001";
        let mut case = Case::good();
        case.mountinfo = "30 1 0:40 / / rw - overlay overlay rw,lowerdir=/x".into();
        case.cmdline = format!("root=UUID={uuid} nexus.snapshot=20261223-231501");
        let layout = case.detect().unwrap();
        assert_eq!(layout.device, Path::new("/dev/disk/by-uuid").join(uuid));
        let id = Id::parse("20261223-231501").unwrap();
        assert_eq!(layout.running, Running::Snapshot(id));
        case.cmdline = "root=UUID=../../sda nexus.snapshot=20261223-231501".into();
        case.refused("was not found");
        case.cmdline = format!("root=UUID={uuid} nexus.snapshot=../x");
        case.refused("invalid ID");
    }

    #[test]
    fn refuses_other_layouts_with_a_reason() {
        let mut case = Case::good();
        case.mountinfo = "30 1 8:2 / / rw - ext4 /dev/sda2 rw".into();
        case.refused("on ext4");

        let mut case = Case::good();
        case.mountinfo = case.mountinfo.replace("/@ ", "/@rootfs ");
        case.refused("/@rootfs");

        let mut case = Case::good();
        case.mountinfo += "50 30 8:1 / /boot rw - ext4 /dev/sda1 rw\n";
        case.refused("/boot");

        let mut case = Case::good();
        case.mountinfo = ROOT_LINE.into();
        case.refused("Personal files");
        // systemd's sandbox mounts the folder onto itself.
        case.mountinfo += "\n41 30 0:26 /@/home /home ro - btrfs /dev/vda2 rw";
        case.refused("Personal files");

        for cmdline in ["root=UUID=x", "rootflags=subvolid=256,subvol=@"] {
            let mut case = Case::good();
            case.cmdline = cmdline.into();
            case.refused("rootflags");
        }

        let mut case = Case::good();
        case.fstab = "UUID=x / btrfs subvolid=256 0 0".into();
        case.refused("fstab");
    }

    #[test]
    fn refuses_a_swap_file_in_the_system_only() {
        let mut case = Case::good();
        case.swaps += "ROOT/swap/swapfile file 1 0 -2\n/dev/vda3 partition 1 0 -3\n";
        case.refused("swap file");
        case.mountinfo += "50 30 0:26 /@swap /swap rw - btrfs /dev/vda2 rw\n";
        assert!(case.detect().is_ok());
    }

    #[test]
    fn decodes_mount_paths() {
        assert_eq!(unescape(r"/a\040b\134c"), r"/a b\c");
        assert_eq!(unescape(r"/a\9"), r"/a\9");
    }
}
