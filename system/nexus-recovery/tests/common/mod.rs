//! A computer with the layout of the installer, on a Btrfs image file.
#![allow(dead_code, clippy::unwrap_used, clippy::expect_used, clippy::panic)]

use std::path::{Path, PathBuf};
use std::process::Command;
use std::sync::{Mutex, MutexGuard, PoisonError};

use nexus_recovery::engine::Engine;
use nexus_recovery::host::Host;

/// Loop devices are few, so one test at a time uses them.
static ONE_AT_A_TIME: Mutex<()> = Mutex::new(());

const CMDLINE: &str = "root=UUID=x ro rootflags=subvol=@ quiet";

/// Only the image file that it makes itself is ever attached or mounted.
pub struct Disk {
    folder: tempfile::TempDir,
    device: String,
    image: PathBuf,
    boots: u32,
    _guard: MutexGuard<'static, ()>,
}

impl Disk {
    /// `None`, with a message, where loop devices or mounts are not allowed.
    pub fn new() -> Option<Self> {
        let guard = ONE_AT_A_TIME.lock().unwrap_or_else(PoisonError::into_inner);
        let folder = tempfile::tempdir().unwrap();
        let image = folder.path().join("disk.img");
        let file = std::fs::File::create(&image).unwrap();
        file.set_len(512 * 1024 * 1024).unwrap();
        run("mkfs.btrfs", &["--quiet", image.to_str().unwrap()]);
        let device = match attach(&image) {
            Ok(device) => device,
            Err(reason) => {
                eprintln!("SKIPPED: needs a privileged container with loop devices: {reason}");
                return None;
            }
        };
        let mut disk = Self {
            folder,
            device,
            image,
            boots: 0,
            _guard: guard,
        };
        for folder in ["root", "top", "run"] {
            std::fs::create_dir(disk.path(folder)).unwrap();
        }
        if let Err(reason) = disk.try_mount("subvolid=5", "top") {
            eprintln!("SKIPPED: needs a privileged container that may mount: {reason}");
            return None;
        }
        for name in ["@", "@home"] {
            run(
                "btrfs",
                &[
                    "-q",
                    "subvolume",
                    "create",
                    disk.top(name).to_str().unwrap(),
                ],
            );
        }
        for folder in ["@/etc/nexus", "@/boot", "@/home"] {
            std::fs::create_dir_all(disk.top(folder)).unwrap();
        }
        std::fs::write(disk.top("@/etc/fstab"), "UUID=x / btrfs subvol=@ 0 0\n").unwrap();
        std::fs::write(disk.top("@/boot/vmlinuz-1"), "kernel").unwrap();
        std::fs::write(disk.top("@/boot/initrd.img-1"), "initrd").unwrap();
        std::fs::write(disk.top("@home/letter"), "first").unwrap();
        std::fs::write(disk.path("cmdline"), CMDLINE).unwrap();
        disk.start();
        Some(disk)
    }

    pub fn path(&self, name: &str) -> PathBuf {
        self.folder.path().join(name)
    }

    /// A path in the running system.
    pub fn root(&self, name: &str) -> PathBuf {
        self.path("root").join(name)
    }

    /// A path in the top level, which the tests see but the service mounts anew.
    pub fn top(&self, name: &str) -> PathBuf {
        self.path("top").join(name)
    }

    pub fn host(&self) -> Host {
        Host {
            root: self.path("root"),
            cmdline: self.path("cmdline"),
            boot_id: self.path("boot_id"),
            runtime: self.path("run"),
            by_uuid: self.path("by-uuid"),
            kernel: "1".into(),
            ..Host::system()
        }
    }

    pub fn engine(&self) -> Engine {
        Engine::new(self.host())
    }

    pub fn config(&self, text: &str) {
        std::fs::write(self.root("etc/nexus/recovery.conf"), text).unwrap();
    }

    fn try_mount(&self, options: &str, target: &str) -> Result<(), String> {
        let target = self.path(target);
        try_run(
            "mount",
            &[
                "-t",
                "btrfs",
                "-o",
                options,
                &self.device,
                target.to_str().unwrap(),
            ],
        )
        .map(drop)
    }

    /// Mounts as the kernel and systemd would, with a new boot ID.
    fn start(&mut self) {
        self.boots += 1;
        std::fs::write(self.path("boot_id"), format!("boot-{}\n", self.boots)).unwrap();
        self.try_mount("subvol=@", "root").unwrap();
        self.try_mount("subvol=@home", "root/home").unwrap();
    }

    fn stop(&self) {
        for target in ["root/home", "root"] {
            let _ = try_run("umount", &[self.path(target).to_str().unwrap()]);
        }
        // The folder is in memory on a real computer.
        for entry in std::fs::read_dir(self.path("run")).unwrap() {
            let path = entry.unwrap().path();
            let _ = std::fs::remove_file(&path);
            let _ = std::fs::remove_dir(&path);
        }
    }

    pub fn restart(&mut self) {
        self.stop();
        self.start();
    }

    /// Goes on with what is on the disk at this moment. What an unmount would
    /// still write is lost.
    pub fn cut_power(&mut self) {
        let copy = self.path("after-power-cut.img");
        std::fs::copy(&self.image, &copy).unwrap();
        self.stop();
        self.detach();
        std::fs::rename(copy, &self.image).unwrap();
        self.device = attach(&self.image).unwrap();
        self.try_mount("subvolid=5", "top").unwrap();
        self.start();
    }

    /// Starts a snapshot from the GRUB menu, with the overlay of systemd.
    pub fn start_snapshot(&mut self, id: &str) {
        self.stop();
        self.boots += 1;
        std::fs::write(self.path("boot_id"), format!("boot-{}\n", self.boots)).unwrap();
        for folder in ["lower", "layer"] {
            std::fs::create_dir_all(self.path(folder)).unwrap();
        }
        self.try_mount(&format!("ro,subvol=@nexus-snapshots/{id}"), "lower")
            .unwrap();
        let text = |name| self.path(name).to_str().unwrap().to_owned();
        run("mount", &["-t", "tmpfs", "tmpfs", &text("layer")]);
        for folder in ["layer/upper", "layer/work"] {
            std::fs::create_dir(self.path(folder)).unwrap();
        }
        let options = format!(
            "lowerdir={},upperdir={},workdir={}",
            text("lower"),
            text("layer/upper"),
            text("layer/work")
        );
        run(
            "mount",
            &["-t", "overlay", "-o", &options, "overlay", &text("root")],
        );
        let uuid = "5f1a2b3c-0000-4000-8000-000000000001";
        std::fs::create_dir_all(self.path("by-uuid")).unwrap();
        let link = self.path("by-uuid").join(uuid);
        if !link.exists() {
            std::os::unix::fs::symlink(&self.device, link).unwrap();
        }
        std::fs::write(
            self.path("cmdline"),
            format!("root=UUID={uuid} rootflags=subvol=/x nexus.snapshot={id}"),
        )
        .unwrap();
    }

    /// Starts the installed system again after `start_snapshot`.
    pub fn leave_snapshot(&mut self) {
        self.stop();
        self.unmount_snapshot();
        std::fs::write(self.path("cmdline"), CMDLINE).unwrap();
        self.start();
    }

    fn unmount_snapshot(&self) {
        for target in ["layer", "lower"] {
            let _ = try_run("umount", &[self.path(target).to_str().unwrap()]);
        }
    }

    fn detach(&self) {
        let _ = try_run("umount", &[self.path("top").to_str().unwrap()]);
        let _ = try_run("losetup", &["--detach", &self.device]);
    }
}

impl Drop for Disk {
    fn drop(&mut self) {
        // The service unmounts by itself. This is for a test that failed.
        let _ = try_run(
            "umount",
            &["--quiet", self.path("run/top").to_str().unwrap()],
        );
        self.stop();
        self.unmount_snapshot();
        self.detach();
    }
}

fn attach(image: &Path) -> Result<String, String> {
    try_run("losetup", &["--find", "--show", image.to_str().unwrap()])
        .map(|output| output.trim().to_owned())
}

fn try_run(program: &str, arguments: &[&str]) -> Result<String, String> {
    let output = Command::new(program)
        .args(arguments)
        .output()
        .unwrap_or_else(|error| panic!("{program}: {error}"));
    if output.status.success() {
        Ok(String::from_utf8(output.stdout).unwrap())
    } else {
        Err(String::from_utf8_lossy(&output.stderr).trim().to_owned())
    }
}

#[track_caller]
pub fn run(program: &str, arguments: &[&str]) -> String {
    try_run(program, arguments).unwrap_or_else(|error| panic!("{program}: {error}"))
}
