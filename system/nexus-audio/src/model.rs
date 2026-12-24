//! What the sound server reports, and what of it NEXUS shows.

use nexus_core::{Dict, Error, Result, dict};

use crate::volume::Levels;

/// The sink that WirePlumber offers while the computer has no output.
const DUMMY_OUTPUT: &str = "auto_null";

#[derive(Clone, Copy, Debug, Eq, Hash, PartialEq)]
pub enum Kind {
    Output,
    Input,
    Playback,
    Capture,
}

impl Kind {
    pub fn device(name: &str) -> Result<Self> {
        match name {
            "output" => Ok(Self::Output),
            "input" => Ok(Self::Input),
            _ => Err(unknown(name, "output or input")),
        }
    }

    pub fn stream(name: &str) -> Result<Self> {
        match name {
            "playback" => Ok(Self::Playback),
            "capture" => Ok(Self::Capture),
            _ => Err(unknown(name, "playback or capture")),
        }
    }

    pub fn any(name: &str) -> Result<Self> {
        Self::device(name)
            .or_else(|_| Self::stream(name))
            .map_err(|_| unknown(name, "output, input, playback or capture"))
    }
}

fn unknown(name: &str, expected: &str) -> Error {
    Error::InvalidArgument(format!("the kind is {expected}, not {name:?}"))
}

/// A device or stream whose volume can be set.
#[derive(Clone, Copy, Debug, Eq, Hash, PartialEq)]
pub struct Target {
    pub kind: Kind,
    pub id: u32,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Device {
    pub target: Target,
    pub name: String,
    pub description: String,
    pub levels: Levels,
    pub muted: bool,
    /// Neither a monitor nor the dummy output.
    pub shown: bool,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Stream {
    pub target: Target,
    pub application: String,
    pub icon: String,
    pub title: String,
    pub device: u32,
    pub levels: Levels,
    pub muted: bool,
}

/// One answer of the sound server.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Snapshot {
    pub default_output: String,
    pub default_input: String,
    /// Outputs and inputs, also those that are not shown.
    pub devices: Vec<Device>,
    pub streams: Vec<Stream>,
}

impl Snapshot {
    /// The default output or input, unless it is one that is not shown.
    pub fn default_device(&self, kind: Kind) -> Option<&Device> {
        let name = match kind {
            Kind::Output => &self.default_output,
            _ => &self.default_input,
        };
        self.device_named(kind, name)
    }

    pub fn device_named(&self, kind: Kind, name: &str) -> Option<&Device> {
        self.devices
            .iter()
            .find(|device| device.shown && device.target.kind == kind && device.name == name)
    }

    /// Volume and mute of anything that is shown.
    pub fn controls(&self, target: Target) -> Option<(&Levels, bool)> {
        let device = self
            .devices
            .iter()
            .find(|device| device.shown && device.target == target)
            .map(|device| (&device.levels, device.muted));
        device.or_else(|| {
            self.streams
                .iter()
                .find(|stream| stream.target == target)
                .map(|stream| (&stream.levels, stream.muted))
        })
    }

    pub fn controls_mut(&mut self, target: Target) -> Option<(&mut Levels, &mut bool)> {
        let device = self
            .devices
            .iter_mut()
            .find(|device| device.shown && device.target == target)
            .map(|device| (&mut device.levels, &mut device.muted));
        device.or_else(|| {
            self.streams
                .iter_mut()
                .find(|stream| stream.target == target)
                .map(|stream| (&mut stream.levels, &mut stream.muted))
        })
    }

    /// Keeps the balance that this snapshot cannot know. See [`Levels::inherit`].
    pub fn inherit(&mut self, earlier: &Self) {
        let targets: Vec<_> = self
            .devices
            .iter()
            .map(|device| device.target)
            .chain(self.streams.iter().map(|stream| stream.target))
            .collect();
        for target in targets {
            if let (Some((levels, _)), Some((old, _))) =
                (self.controls_mut(target), earlier.controls(target))
            {
                levels.inherit(old);
            }
        }
    }

    fn device_list(&self, kind: Kind) -> Vec<DeviceView> {
        let default = self.default_device(kind).map(|device| device.target.id);
        self.devices
            .iter()
            .filter(|device| device.shown && device.target.kind == kind)
            .map(|device| DeviceView {
                id: device.target.id,
                name: device.name.clone(),
                description: device.description.clone(),
                volume: device.levels.volume(),
                muted: device.muted,
                default: Some(device.target.id) == default,
            })
            .collect()
    }

    fn stream_list(&self) -> Vec<StreamView> {
        self.streams
            .iter()
            .map(|stream| {
                let (direction, device_kind) = match stream.target.kind {
                    Kind::Capture => ("capture", Kind::Input),
                    _ => ("playback", Kind::Output),
                };
                let target = Target {
                    kind: device_kind,
                    id: stream.device,
                };
                // A screen recorder captures a monitor, which has a name too.
                let device = self.devices.iter().find(|device| device.target == target);
                StreamView {
                    id: stream.target.id,
                    application: stream.application.clone(),
                    icon: stream.icon.clone(),
                    title: stream.title.clone(),
                    direction,
                    device: device.map(|device| device.name.clone()).unwrap_or_default(),
                    volume: stream.levels.volume(),
                    muted: stream.muted,
                }
            })
            .collect()
    }
}

/// Whether to show a sink or source. `monitor` is set for the source that
/// carries the sound of an output.
pub fn shows_device(name: &str, monitor: bool) -> bool {
    !monitor && name != DUMMY_OUTPUT
}

/// Describes a stream from its properties, or returns `None` for one that is
/// not a program playing or recording sound.
pub fn stream(
    target: Target,
    device: u32,
    levels: Levels,
    muted: bool,
    name: Option<&str>,
    property: impl Fn(&str) -> Option<String>,
) -> Option<Stream> {
    let is = |key: &str, value: &str| property(key).is_some_and(|text| text == value);
    // Level meters, as in Plasma and pavucontrol.
    let meter = is("stream.monitor", "true") || is("resample.peaks", "true");
    // The two ends of a loopback, filter or echo canceller.
    let filter = property("node.link-group").is_some();
    // Sounds of notifications end before anyone could reach their slider.
    let event = is("media.role", "event") || is("media.role", "Notification");
    if meter || filter || event {
        return None;
    }
    let first = |keys: &[&str]| {
        keys.iter()
            .filter_map(|key| property(key))
            .find(|text| !text.is_empty())
            .unwrap_or_default()
    };
    Some(Stream {
        target,
        application: first(&[
            "application.name",
            "application.process.binary",
            "node.name",
        ]),
        icon: first(&[
            "application.icon_name",
            "media.icon_name",
            "window.icon_name",
            // For Flatpak applications the ID is also the name of the icon.
            "pipewire.access.portal.app_id",
            "application.id",
        ]),
        title: match name {
            Some(name) if !name.is_empty() => name.to_owned(),
            _ => first(&["media.name"]),
        },
        device,
        levels,
        muted,
    })
}

#[derive(Clone, Debug, PartialEq)]
pub struct DeviceView {
    pub id: u32,
    pub name: String,
    pub description: String,
    pub volume: f64,
    pub muted: bool,
    pub default: bool,
}

impl DeviceView {
    pub fn dict(&self) -> Dict {
        dict! {
            "id" => self.id,
            "name" => self.name.as_str(),
            "description" => self.description.as_str(),
            "volume" => self.volume,
            "muted" => self.muted,
            "default" => self.default,
        }
    }
}

#[derive(Clone, Debug, PartialEq)]
pub struct StreamView {
    pub id: u32,
    pub application: String,
    pub icon: String,
    pub title: String,
    pub direction: &'static str,
    pub device: String,
    pub volume: f64,
    pub muted: bool,
}

impl StreamView {
    pub fn dict(&self) -> Dict {
        dict! {
            "id" => self.id,
            "application" => self.application.as_str(),
            "icon" => self.icon.as_str(),
            "title" => self.title.as_str(),
            "direction" => self.direction,
            "device" => self.device.as_str(),
            "volume" => self.volume,
            "muted" => self.muted,
        }
    }
}

/// The values of all properties of the interface.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct View {
    pub available: bool,
    pub outputs: Vec<DeviceView>,
    pub inputs: Vec<DeviceView>,
    pub streams: Vec<StreamView>,
    pub volume: f64,
    pub muted: bool,
    pub input_volume: f64,
    pub input_muted: bool,
}

impl View {
    pub fn new(available: bool, snapshot: &Snapshot) -> Self {
        let default = |kind| {
            snapshot
                .default_device(kind)
                .map(|device| (device.levels.volume(), device.muted))
                .unwrap_or_default()
        };
        let (volume, muted) = default(Kind::Output);
        let (input_volume, input_muted) = default(Kind::Input);
        Self {
            available,
            outputs: snapshot.device_list(Kind::Output),
            inputs: snapshot.device_list(Kind::Input),
            streams: snapshot.stream_list(),
            volume,
            muted,
            input_volume,
            input_muted,
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const STREAM: Target = Target {
        kind: Kind::Capture,
        id: 7,
    };

    fn from_properties(properties: &[(&str, &str)]) -> Option<Stream> {
        stream(STREAM, 1, Levels::new(vec![65536]), false, None, |key| {
            properties
                .iter()
                .find(|(name, _)| *name == key)
                .map(|(_, value)| (*value).to_owned())
        })
    }

    fn device(kind: Kind, id: u32, name: &str, shown: bool) -> Device {
        Device {
            target: Target { kind, id },
            name: name.into(),
            description: name.to_uppercase(),
            levels: Levels::new(vec![65536, 32768]),
            muted: false,
            shown,
        }
    }

    #[test]
    fn leaves_internal_streams_out() {
        for property in [
            ("stream.monitor", "true"),
            ("resample.peaks", "true"),
            ("node.link-group", "loopback-1"),
            ("media.role", "event"),
        ] {
            let properties = [("application.name", "Player"), property];
            assert_eq!(from_properties(&properties), None, "{property:?}");
        }
    }

    #[test]
    fn describes_a_stream() {
        let stream = from_properties(&[
            ("application.name", ""),
            ("application.process.binary", "player"),
            ("application.id", "org.example.Player"),
            ("media.name", "Tür ♫"),
            ("media.role", "music"),
        ])
        .unwrap();
        assert_eq!(stream.application, "player");
        assert_eq!(stream.icon, "org.example.Player");
        assert_eq!(stream.title, "Tür ♫");
    }

    #[test]
    fn a_monitor_is_no_input_but_names_its_streams() {
        let snapshot = Snapshot {
            default_output: "speaker".into(),
            default_input: "speaker.monitor".into(),
            devices: vec![
                device(Kind::Output, 1, "speaker", true),
                // The server uses the ID of the output again for its monitor.
                device(Kind::Input, 1, "speaker.monitor", false),
            ],
            streams: from_properties(&[]).into_iter().collect(),
        };
        let view = View::new(true, &snapshot);
        assert_eq!(view.inputs, []);
        assert_eq!((view.volume, view.input_volume), (1.0, 0.0));
        assert!(view.outputs[0].default);
        assert_eq!(view.streams[0].device, "speaker.monitor");
        assert!(
            snapshot
                .controls(Target {
                    kind: Kind::Input,
                    id: 1
                })
                .is_none()
        );
    }

    #[test]
    fn checks_kinds() {
        assert_eq!(Kind::any("capture"), Ok(Kind::Capture));
        assert!(matches!(
            Kind::device("playback"),
            Err(Error::InvalidArgument(_))
        ));
        assert!(matches!(Kind::any(""), Err(Error::InvalidArgument(_))));
    }

    #[test]
    fn hides_the_dummy_output() {
        assert!(!shows_device("auto_null", false));
        assert!(!shows_device("speaker.monitor", true));
        assert!(shows_device("speaker", false));
    }
}
