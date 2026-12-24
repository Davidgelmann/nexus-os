//! Runs the real NetworkManager without touching the network of the computer.
//!
//! It gets its own network, mount and host name namespaces and a private bus.
//! All links it can see are the ones that a test adds.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]
#![allow(dead_code)]

use std::fs;
use std::path::PathBuf;
use std::process::{Command, Stdio};

use nexus_core::testing::{Process, TestBuses, eventually, wait_for_name};

/// Folders that NetworkManager writes to. Only a copy in memory is visible to
/// the one in the test.
const HIDDEN: [&str; 4] = [
    "/etc/NetworkManager",
    "/etc/netplan",
    "/run",
    "/var/lib/NetworkManager",
];

const CONFIGURATION: &str = "\
[main]
plugins=keyfile
dhcp=internal
dns=none
rc-manager=unmanaged
hostname-mode=none
auth-polkit=false
no-auto-default=*

[connectivity]
enabled=false
";

pub struct RealNetworkManager {
    /// Keeps the namespaces. Everything else joins them.
    holder: Process,
    folder: tempfile::TempDir,
    system_bus: String,
    daemon: Option<Process>,
}

impl RealNetworkManager {
    pub async fn start(buses: &TestBuses) -> Self {
        let holder = Command::new("unshare")
            .args(["--net", "--uts", "--mount", "--propagation", "private"])
            .args(["sleep", "infinity"])
            .spawn()
            .expect("unshare is missing");
        let mut real = Self {
            holder: Process(holder),
            folder: tempfile::tempdir().unwrap(),
            system_bus: buses.system_address().to_owned(),
            daemon: None,
        };
        // unshare becomes "sleep" once the namespaces are ready.
        eventually(
            "the namespaces are ready (this test needs root)",
            async || fs::read_to_string(real.proc("comm")).is_ok_and(|name| name.trim() == "sleep"),
        )
        .await;
        real.check_isolation();

        // Without this, /sys shows the links of the computer. Read-only also
        // tells NetworkManager not to wait for udev.
        real.run(&["mount", "-t", "sysfs", "-o", "ro", "sysfs", "/sys"]);
        for folder in HIDDEN {
            if fs::exists(folder).unwrap() {
                real.run(&["mount", "-t", "tmpfs", "tmpfs", folder]);
            }
        }
        // Radio switches belong to the whole computer.
        if fs::exists("/dev/rfkill").unwrap() {
            real.run(&["mount", "--bind", "/dev/null", "/dev/rfkill"]);
        }
        real.run(&["ip", "link", "set", "lo", "up"]);
        real.start_daemon(buses).await;
        real
    }

    fn proc(&self, file: &str) -> PathBuf {
        PathBuf::from(format!("/proc/{}/{file}", self.holder.0.id()))
    }

    /// A file as NetworkManager sees it. `path` starts below the root folder.
    pub fn root(&self, path: &str) -> PathBuf {
        self.proc("root").join(path)
    }

    /// Stops the test before anything runs if the namespaces are not separate.
    fn check_isolation(&self) {
        for namespace in ["ns/net", "ns/mnt", "ns/uts"] {
            let ours = fs::read_link(PathBuf::from("/proc/self").join(namespace)).unwrap();
            let theirs = fs::read_link(self.proc(namespace)).unwrap();
            assert_ne!(ours, theirs, "{namespace} is shared with the computer");
        }
        let links = fs::read_to_string(self.proc("net/dev")).unwrap();
        for link in links.lines().skip(2) {
            assert!(
                link.trim_start().starts_with("lo:"),
                "unexpected link {link}"
            );
        }
    }

    fn command(&self, arguments: &[&str]) -> Command {
        let mut command = Command::new("nsenter");
        command
            .args(["--target", &self.holder.0.id().to_string()])
            .args(["--net", "--uts", "--mount", "--"])
            .args(arguments);
        command
    }

    /// Runs a program inside the namespaces.
    pub fn run(&self, arguments: &[&str]) {
        let status = self.command(arguments).status().unwrap();
        assert!(status.success(), "{arguments:?} failed");
    }

    pub async fn start_daemon(&mut self, buses: &TestBuses) {
        let folder = |name: &str| self.folder.path().join(name).display().to_string();
        fs::write(folder("NetworkManager.conf"), CONFIGURATION).unwrap();
        for name in ["conf.d", "intern.d"] {
            fs::create_dir_all(folder(name)).unwrap();
        }
        let log = fs::File::create(folder("log")).unwrap();
        let daemon = self
            .command(&["NetworkManager", "--no-daemon"])
            .args(["--config", &folder("NetworkManager.conf")])
            .args(["--config-dir", &folder("conf.d")])
            .args(["--system-config-dir", &folder("conf.d")])
            .args(["--intern-config", &folder("intern.conf")])
            .args(["--state-file", &folder("state")])
            .args(["--pid-file", &folder("pid")])
            .env("DBUS_SYSTEM_BUS_ADDRESS", &self.system_bus)
            .stdout(Stdio::from(log.try_clone().unwrap()))
            .stderr(Stdio::from(log))
            .spawn()
            .unwrap();
        self.daemon = Some(Process(daemon));
        let system = buses.system_client().await;
        wait_for_name(&system, "org.freedesktop.NetworkManager").await;
    }

    pub fn stop_daemon(&mut self) {
        self.daemon = None;
    }

    pub fn log(&self) -> String {
        fs::read_to_string(self.folder.path().join("log")).unwrap()
    }
}
