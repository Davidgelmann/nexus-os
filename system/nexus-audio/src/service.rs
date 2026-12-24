//! The D-Bus interface `io.github.davidgelmann.Nexus1.Audio`.

use std::borrow::Cow;
use std::collections::HashMap;

use nexus_core::bus::ROOT_PATH;
use nexus_core::{Context, Dict, Result};
use zbus::fdo::Properties;
use zbus::message::Header;
use zbus::names::InterfaceName;
use zbus::object_server::InterfaceRef;
use zbus::{Variant, interface};

use crate::mixer::{Caller, Mixer, Setting};
use crate::model::{DeviceView, Kind, StreamView, Target, View};
use crate::volume;

const NAME: &str = "io.github.davidgelmann.Nexus1.Audio";

/// The object on the bus.
struct Audio {
    mixer: Mixer,
    /// What clients were told. Properties are read from here, so that reading
    /// them never contradicts the last `PropertiesChanged`.
    view: View,
}

pub async fn start(context: &Context, mixer: Mixer) -> Result<()> {
    let path = format!("{ROOT_PATH}/Audio");
    let audio = Audio {
        mixer: mixer.clone(),
        view: mixer.view(),
    };
    let server = context.session.object_server();
    server.at(path.as_str(), audio).await?;
    let interface = server.interface::<_, Audio>(path.as_str()).await?;
    tokio::spawn(announce(interface, mixer));
    Ok(())
}

/// Tells clients about changes, one signal for all that belong together.
async fn announce(interface: InterfaceRef<Audio>, mixer: Mixer) {
    loop {
        mixer.changed().await;
        // Setters hold this lock until their own signal is out, so signals
        // are in the order of the changes.
        let mut audio = interface.get_mut().await;
        let view = mixer.view();
        let changed = differences(&audio.view, &view);
        if changed.is_empty() {
            continue;
        }
        let result = Properties::properties_changed(
            interface.signal_emitter(),
            InterfaceName::from_static_str_unchecked(NAME),
            changed,
            Cow::Borrowed(&[]),
        )
        .await;
        audio.view = view;
        if let Err(error) = result {
            tracing::warn!(%error, "a change could not be announced");
        }
    }
}

/// The properties that differ, with their new values.
fn differences(old: &View, new: &View) -> HashMap<&'static str, Variant<'static>> {
    let mut changed = HashMap::new();
    let mut add = |name, differs: bool, value: Variant<'static>| {
        if differs {
            changed.insert(name, value);
        }
    };
    add(
        "Available",
        old.available != new.available,
        new.available.into(),
    );
    add(
        "Outputs",
        old.outputs != new.outputs,
        devices(&new.outputs).into(),
    );
    add(
        "Inputs",
        old.inputs != new.inputs,
        devices(&new.inputs).into(),
    );
    add(
        "Streams",
        old.streams != new.streams,
        streams(&new.streams).into(),
    );
    add("Volume", old.volume != new.volume, new.volume.into());
    add("Muted", old.muted != new.muted, new.muted.into());
    add(
        "InputVolume",
        old.input_volume != new.input_volume,
        new.input_volume.into(),
    );
    add(
        "InputMuted",
        old.input_muted != new.input_muted,
        new.input_muted.into(),
    );
    changed
}

fn devices(list: &[DeviceView]) -> Vec<Dict> {
    list.iter().map(DeviceView::dict).collect()
}

fn streams(list: &[StreamView]) -> Vec<Dict> {
    list.iter().map(StreamView::dict).collect()
}

fn caller(header: Option<&Header<'_>>) -> Caller {
    let Some(header) = header else {
        return Caller::default();
    };
    Caller {
        name: header.sender().map(ToString::to_string).unwrap_or_default(),
        serial: header.primary().serial_num().get(),
    }
}

impl Audio {
    fn set_default_device(
        &self,
        kind: Kind,
        setting: Setting,
        header: Option<&Header<'_>>,
    ) -> Result<()> {
        let target = self.mixer.default_target(kind)?;
        self.mixer.set(target, setting, caller(header))
    }
}

// zbus holds a lock on this object while a method runs. Whatever a slider calls
// must therefore not wait for the sound server: the calls would queue up behind
// the first one, and nobody could read a property.
#[interface(name = "io.github.davidgelmann.Nexus1.Audio")]
impl Audio {
    #[zbus(property)]
    fn available(&self) -> bool {
        self.view.available
    }

    #[zbus(property)]
    fn outputs(&self) -> Vec<Dict> {
        devices(&self.view.outputs)
    }

    #[zbus(property)]
    fn inputs(&self) -> Vec<Dict> {
        devices(&self.view.inputs)
    }

    #[zbus(property)]
    fn streams(&self) -> Vec<Dict> {
        streams(&self.view.streams)
    }

    #[zbus(property)]
    fn volume(&self) -> f64 {
        self.view.volume
    }

    // The setters take `&mut self` so that zbus holds the lock while it sends
    // the signal that belongs to them.
    #[zbus(property)]
    fn set_volume(
        &mut self,
        volume: f64,
        #[zbus(header)] header: Option<Header<'_>>,
    ) -> Result<()> {
        let volume = volume::check(volume)?;
        self.set_default_device(Kind::Output, Setting::Volume(volume), header.as_ref())?;
        self.view.volume = self.mixer.view().volume;
        Ok(())
    }

    #[zbus(property)]
    fn muted(&self) -> bool {
        self.view.muted
    }

    #[zbus(property)]
    fn set_muted(&mut self, muted: bool, #[zbus(header)] header: Option<Header<'_>>) -> Result<()> {
        self.set_default_device(Kind::Output, Setting::Muted(muted), header.as_ref())?;
        self.view.muted = self.mixer.view().muted;
        Ok(())
    }

    #[zbus(property)]
    fn input_volume(&self) -> f64 {
        self.view.input_volume
    }

    #[zbus(property)]
    fn set_input_volume(
        &mut self,
        volume: f64,
        #[zbus(header)] header: Option<Header<'_>>,
    ) -> Result<()> {
        let volume = volume::check(volume)?;
        self.set_default_device(Kind::Input, Setting::Volume(volume), header.as_ref())?;
        self.view.input_volume = self.mixer.view().input_volume;
        Ok(())
    }

    #[zbus(property)]
    fn input_muted(&self) -> bool {
        self.view.input_muted
    }

    #[zbus(property)]
    fn set_input_muted(
        &mut self,
        muted: bool,
        #[zbus(header)] header: Option<Header<'_>>,
    ) -> Result<()> {
        self.set_default_device(Kind::Input, Setting::Muted(muted), header.as_ref())?;
        self.view.input_muted = self.mixer.view().input_muted;
        Ok(())
    }

    async fn set_default(&self, kind: &str, name: &str) -> Result<()> {
        self.mixer.set_default(Kind::device(kind)?, name).await
    }

    #[zbus(name = "SetVolume")]
    fn set_volume_of(
        &self,
        kind: &str,
        id: u32,
        volume: f64,
        #[zbus(header)] header: Header<'_>,
    ) -> Result<()> {
        let kind = Kind::any(kind)?;
        let setting = Setting::Volume(volume::check(volume)?);
        self.mixer
            .set(Target { kind, id }, setting, caller(Some(&header)))
    }

    #[zbus(name = "SetMuted")]
    fn set_muted_of(
        &self,
        kind: &str,
        id: u32,
        muted: bool,
        #[zbus(header)] header: Header<'_>,
    ) -> Result<()> {
        let kind = Kind::any(kind)?;
        self.mixer.set(
            Target { kind, id },
            Setting::Muted(muted),
            caller(Some(&header)),
        )
    }

    async fn move_stream(&self, kind: &str, id: u32, device: &str) -> Result<()> {
        let kind = Kind::stream(kind)?;
        self.mixer.move_stream(Target { kind, id }, device).await
    }
}
