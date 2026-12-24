//! A real PipeWire, WirePlumber and pipewire-pulse in a private directory.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

use std::os::unix::net::UnixStream;
use std::path::Path;
use std::process::{Command, Stdio};

use nexus_core::Dict;
use nexus_core::testing::{Process, TestBuses, eventually};
use tempfile::TempDir;

#[zbus::proxy(
    interface = "io.github.davidgelmann.Nexus1.Audio",
    default_service = "io.github.davidgelmann.Nexus1",
    default_path = "/io/github/davidgelmann/Nexus1/Audio"
)]
pub trait Audio {
    fn set_default(&self, kind: &str, name: &str) -> nexus_core::Result<()>;
    #[zbus(name = "SetVolume")]
    fn set_volume_of(&self, kind: &str, id: u32, volume: f64) -> nexus_core::Result<()>;
    #[zbus(name = "SetMuted")]
    fn set_muted_of(&self, kind: &str, id: u32, muted: bool) -> nexus_core::Result<()>;
    fn move_stream(&self, kind: &str, id: u32, device: &str) -> nexus_core::Result<()>;

    #[zbus(property)]
    fn available(&self) -> zbus::Result<bool>;
    #[zbus(property)]
    fn outputs(&self) -> zbus::Result<Vec<Dict>>;
    #[zbus(property)]
    fn inputs(&self) -> zbus::Result<Vec<Dict>>;
    #[zbus(property)]
    fn streams(&self) -> zbus::Result<Vec<Dict>>;
    #[zbus(property)]
    fn volume(&self) -> zbus::Result<f64>;
    #[zbus(property)]
    fn set_volume(&self, volume: f64) -> zbus::Result<()>;
    #[zbus(property)]
    fn muted(&self) -> zbus::Result<bool>;
    #[zbus(property)]
    fn set_muted(&self, muted: bool) -> zbus::Result<()>;
    #[zbus(property)]
    fn input_volume(&self) -> zbus::Result<f64>;
    #[zbus(property)]
    fn set_input_volume(&self, volume: f64) -> zbus::Result<()>;
    #[zbus(property)]
    fn input_muted(&self) -> zbus::Result<bool>;
    #[zbus(property)]
    fn set_input_muted(&self, muted: bool) -> zbus::Result<()>;
}

/// The error of a property setter, by its name on the bus.
pub fn refusal(result: zbus::Result<()>) -> nexus_core::Result<()> {
    result.map_err(nexus_core::Error::from)
}

pub struct SoundServer {
    // Dropped first: the daemons need the directory.
    daemons: Vec<Process>,
    directory: TempDir,
    bus: String,
}

impl SoundServer {
    /// Prepares the directory. No daemon runs yet.
    pub fn new(buses: &TestBuses) -> Self {
        let directory = tempfile::tempdir().unwrap();
        // systemd creates this for the socket. Without it, pactl and
        // pipewire-pulse both try to, and the daemon gives up if it is second.
        std::fs::create_dir(directory.path().join("pulse")).unwrap();
        Self {
            daemons: Vec::new(),
            directory,
            bus: buses.session_address().to_owned(),
        }
    }

    pub fn address(&self) -> String {
        format!("unix:{}", self.path().join("pulse/native").display())
    }

    fn path(&self) -> &Path {
        self.directory.path()
    }

    fn command(&self, program: &str) -> Command {
        let mut command = Command::new(program);
        command
            .env("XDG_RUNTIME_DIR", self.path())
            .env("XDG_STATE_HOME", self.path().join("state"))
            .env("XDG_CONFIG_HOME", self.path().join("config"))
            .env("HOME", self.path())
            .env("DBUS_SESSION_BUS_ADDRESS", &self.bus)
            // Keeps WirePlumber away from the devices of the computer.
            .env("DBUS_SYSTEM_BUS_ADDRESS", &self.bus)
            .env("LC_ALL", "C.UTF-8")
            .env_remove("PULSE_SERVER")
            .stdin(Stdio::null())
            .stdout(Stdio::null())
            .stderr(Stdio::null());
        command
    }

    /// Starts a program that is stopped with the result.
    pub fn spawn(&self, program: &str, arguments: &[&str]) -> Process {
        let child = self.command(program).args(arguments).spawn();
        Process(child.unwrap_or_else(|error| panic!("{program}: {error}")))
    }

    pub async fn start(&mut self) {
        self.daemons.push(self.spawn("pipewire", &[]));
        eventually("PipeWire listens", async || {
            // A stopped PipeWire leaves its socket behind.
            // WirePlumber uses the second one, which comes last.
            ["pipewire-0", "pipewire-0-manager"]
                .iter()
                .all(|name| UnixStream::connect(self.path().join(name)).is_ok())
        })
        .await;
        self.daemons.push(self.spawn("wireplumber", &[]));
        self.daemons.push(self.spawn("pipewire-pulse", &[]));
        // WirePlumber creates this one, so then all three work.
        eventually("the dummy output exists", async || {
            self.try_pactl(&["get-sink-volume", "auto_null"]).is_some()
        })
        .await;
    }

    pub fn stop(&mut self) {
        // The last one started depends on the others.
        while self.daemons.pop().is_some() {}
    }

    /// Suspends pipewire-pulse, as if it hung.
    pub fn freeze(&self) {
        let id = self.daemons.last().unwrap().0.id().to_string();
        assert!(
            Command::new("kill")
                .args(["-STOP", &id])
                .status()
                .unwrap()
                .success()
        );
    }

    pub fn try_pactl(&self, arguments: &[&str]) -> Option<String> {
        let output = self
            .command("pactl")
            .args(arguments)
            .stdout(Stdio::piped())
            .output()
            .unwrap();
        output
            .status
            .success()
            .then(|| String::from_utf8(output.stdout).unwrap())
    }

    /// Another program that controls the server.
    pub fn pactl(&self, arguments: &[&str]) -> String {
        self.try_pactl(arguments)
            .unwrap_or_else(|| panic!("pactl {arguments:?} failed"))
    }

    pub fn add_output(&self, name: &str, description: &str) {
        self.add(name, description, "Audio/Sink");
    }

    pub fn add_input(&self, name: &str, description: &str) {
        self.add(name, description, "Audio/Source/Virtual");
    }

    fn add(&self, name: &str, description: &str, class: &str) {
        self.pactl(&[
            "load-module",
            "module-null-sink",
            &format!("sink_name={name}"),
            &format!("media.class={class}"),
            &format!("sink_properties='device.description=\"{description}\"'"),
        ]);
    }

    /// The volumes that pactl shows, one for each channel: `["50%", "25%"]`.
    pub fn percents(&self, name: &str) -> Vec<String> {
        self.pactl(&["get-sink-volume", name])
            .split_whitespace()
            .filter(|word| word.ends_with('%'))
            .map(str::to_owned)
            .collect()
    }
}

pub fn text(dict: &Dict, key: &str) -> String {
    dict[key].try_clone().unwrap().try_into().unwrap()
}

pub fn number(dict: &Dict, key: &str) -> u32 {
    dict[key].try_clone().unwrap().try_into().unwrap()
}

pub fn fraction(dict: &Dict, key: &str) -> f64 {
    dict[key].try_clone().unwrap().try_into().unwrap()
}

pub fn flag(dict: &Dict, key: &str) -> bool {
    dict[key].try_clone().unwrap().try_into().unwrap()
}

/// The entry where `key` is `value`.
pub fn find(list: &[Dict], key: &str, value: &str) -> Option<Dict> {
    let dict = list.iter().find(|dict| text(dict, key) == value)?;
    let copy =
        |(key, value): (&String, &zbus::OwnedVariant)| (key.clone(), value.try_clone().unwrap());
    Some(dict.iter().map(copy).collect())
}
