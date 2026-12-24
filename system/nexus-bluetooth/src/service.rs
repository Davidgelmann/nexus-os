//! The interface on the session bus.

use std::borrow::Cow;
use std::collections::HashMap;
use std::future::Future;
use std::sync::Arc;
use std::time::Duration;

use nexus_core::{Dict, Error, Result, dict};
use tokio::sync::{Mutex, MutexGuard, mpsc};
use zbus::message::Header;
use zbus::names::{InterfaceName, OwnedUniqueName};
use zbus::object_server::SignalEmitter;
use zbus::{fdo, interface};

use crate::address::{Address, Peer};
use crate::bluez::{self, DeviceProxy, client_error};
use crate::model::State;
use crate::prompts::{Effect, Event};
use crate::{Shared, discovery, no_adapter};

pub const PATH: &str = "/io/github/davidgelmann/Nexus1/Bluetooth";
const INTERFACE: &str = "io.github.davidgelmann.Nexus1.Bluetooth";
/// A setter waits this long until BlueZ reports the new value.
const SETTLE: Duration = Duration::from_secs(2);

/// Lets the requests for one switch take turns, so that the last one wins.
#[derive(Default)]
struct Turns {
    /// Sender and serial number of the last request that had its turn. The lock
    /// serves its waiters in order.
    last: Mutex<Option<(String, u32)>>,
}

impl Turns {
    /// Waits for the requests before this one. `None` means that the same
    /// client has already asked again: zbus runs each call in its own task, so
    /// two quick ones can get here in the wrong order.
    async fn wait(
        &self,
        header: Option<Header<'_>>,
    ) -> Option<MutexGuard<'_, Option<(String, u32)>>> {
        let mut last = self.last.lock().await;
        if let Some(header) = &header
            && let Some(sender) = header.sender()
        {
            let serial = header.primary().serial_num().get();
            if let Some((name, newest)) = &*last
                && name == sender.as_str()
                && serial < *newest
            {
                return None;
            }
            *last = Some((sender.to_string(), serial));
        }
        Some(last)
    }
}

pub struct Bluetooth {
    shared: Arc<Shared>,
    enabled: Turns,
    discoverable: Turns,
}

/// The device that a method is about.
struct Target {
    owner: OwnedUniqueName,
    adapter: String,
    path: String,
    trusted: bool,
}

impl Bluetooth {
    pub fn new(shared: Arc<Shared>) -> Self {
        Self {
            shared,
            enabled: Turns::default(),
            discoverable: Turns::default(),
        }
    }

    fn target(&self, address: &Address) -> Result<Target> {
        let model = self.shared.model.borrow();
        let (Some(owner), Some(adapter)) = (&model.owner, model.adapter()) else {
            return Err(no_adapter());
        };
        let (path, device) = model
            .device(address)
            .ok_or_else(|| Error::NotFound(format!("there is no device {address}")))?;
        Ok(Target {
            owner: owner.clone(),
            adapter: adapter.to_owned(),
            path: path.to_owned(),
            trusted: device.trusted,
        })
    }

    async fn device(&self, target: &Target) -> Result<DeviceProxy<'static>> {
        bluez::device(&self.shared.system, &target.owner, &target.path)
            .await
            .map_err(client_error)
    }

    /// BlueZ says only "Failed" for some calls while the adapter is off.
    fn explain(&self, error: zbus::Error) -> Error {
        let error = client_error(error);
        let off = {
            let model = self.shared.model.borrow();
            model.adapter().is_some() && model.powered_adapter().is_none()
        };
        match error {
            Error::Failed(_) if off => Error::NotAvailable("Bluetooth is turned off".into()),
            error => error,
        }
    }

    /// Waits until clients can read the new value, so that the signal which
    /// zbus sends after a setter has it.
    async fn settle(&self, reached: impl Fn(&State) -> bool) -> Result<()> {
        let mut state = self.shared.state.subscribe();
        let wait = state.wait_for(|state| !state.available || reached(state));
        match tokio::time::timeout(SETTLE, wait).await {
            Ok(Ok(state)) if state.available => Ok(()),
            Ok(_) => Err(no_adapter()),
            Err(_) => Err(Error::Failed(
                "BlueZ accepted the change but did not make it in time".into(),
            )),
        }
    }

    /// The path of the device that a client means. A prompt keeps the address
    /// that it was announced with.
    fn path(&self, address: &Address) -> Option<String> {
        self.shared.prompts.find(address).or_else(|| {
            let model = self.shared.model.borrow();
            model.device(address).map(|(path, _)| path.to_owned())
        })
    }

    fn is_paired(&self, path: &str) -> bool {
        let model = self.shared.model.borrow();
        model.device_at(path).is_some_and(|device| device.paired)
    }
}

#[interface(name = "io.github.davidgelmann.Nexus1.Bluetooth")]
impl Bluetooth {
    #[zbus(property)]
    async fn available(&self) -> bool {
        self.shared.state.borrow().available
    }

    #[zbus(property)]
    async fn enabled(&self) -> bool {
        self.shared.state.borrow().enabled
    }

    #[zbus(property)]
    async fn set_enabled(
        &self,
        value: bool,
        #[zbus(header)] header: Option<Header<'_>>,
    ) -> Result<()> {
        let Some(_turn) = self.enabled.wait(header).await else {
            return Ok(());
        };
        let (owner, adapters) = {
            let model = self.shared.model.borrow();
            let (Some(owner), Some(adapter)) = (&model.owner, model.adapter()) else {
                return Err(no_adapter());
            };
            // Another adapter that stays on would take over at once.
            let mut adapters = if value {
                Vec::new()
            } else {
                model.powered_adapters()
            };
            // It can be on its way to being turned on.
            if adapters.is_empty() {
                adapters.push(adapter.to_owned());
            }
            (owner.clone(), adapters)
        };
        for adapter in adapters {
            bluez::adapter(&self.shared.system, &owner, &adapter)
                .await
                .map_err(client_error)?
                .set_powered(value)
                .await
                .map_err(client_error)?;
        }
        self.settle(|state| state.enabled == value).await
    }

    #[zbus(property)]
    async fn discoverable(&self) -> bool {
        self.shared.state.borrow().discoverable
    }

    #[zbus(property)]
    async fn set_discoverable(
        &self,
        value: bool,
        #[zbus(header)] header: Option<Header<'_>>,
    ) -> Result<()> {
        let Some(_turn) = self.discoverable.wait(header).await else {
            return Ok(());
        };
        let (owner, adapter) = {
            let model = self.shared.model.borrow();
            model
                .owner
                .clone()
                .zip(model.adapter().map(str::to_owned))
                .ok_or_else(no_adapter)?
        };
        bluez::adapter(&self.shared.system, &owner, &adapter)
            .await
            .map_err(client_error)?
            .set_discoverable(value)
            .await
            .map_err(|error| self.explain(error))?;
        self.settle(|state| state.discoverable == value).await
    }

    #[zbus(property)]
    async fn discovering(&self) -> bool {
        self.shared.state.borrow().discovering
    }

    #[zbus(property)]
    async fn devices(&self) -> Vec<Dict> {
        self.shared.state.borrow().devices.clone()
    }

    async fn start_discovery(&self, #[zbus(header)] header: Header<'_>) -> Result<()> {
        discovery::start(&self.shared, caller(&header)?).await
    }

    async fn stop_discovery(&self, #[zbus(header)] header: Header<'_>) -> Result<()> {
        discovery::stop(&self.shared, &caller(&header)?).await;
        Ok(())
    }

    async fn pair(&self, address: &str) -> Result<()> {
        let address = Address::parse(address)?;
        let target = self.target(&address)?;
        let device = self.device(&target).await?;
        let peer = Peer {
            path: target.path,
            address,
        };
        let pairing = self.shared.pairings.start(&peer, &self.shared.prompts)?;
        // Only the trust is missing then. BlueZ would try the other radio of a
        // device that has two.
        if !self.is_paired(&peer.path) {
            match device.pair().await {
                Err(error) if bluez::is(&error, "AlreadyExists") => {}
                Err(error) => {
                    return Err(if pairing.declined() {
                        Error::Cancelled("the person refused the pairing".into())
                    } else {
                        self.explain(error)
                    });
                }
                Ok(()) => tracing::info!(address = %peer.address, "paired"),
            }
        }
        // From here on, CancelPairing of BlueZ would remove the new keys.
        pairing.finish(true);
        if !target.trusted {
            device.set_trusted(true).await.map_err(client_error)?;
        }
        Ok(())
    }

    async fn cancel_pairing(&self, address: &str) -> Result<()> {
        let address = Address::parse(address)?;
        let none = || Error::NotFound(format!("{address} is not being paired"));
        let path = self.path(&address).ok_or_else(none)?;
        // BlueZ must only be asked during a pairing: else its CancelPairing
        // removes the keys of the device. It answers Pair some seconds after
        // the device is paired, when it knows the services of the device.
        if self.shared.pairings.is_running(&path) && !self.is_paired(&path) {
            let owner = self.shared.model.borrow().owner.clone();
            let owner = owner.ok_or_else(no_adapter)?;
            return bluez::device(&self.shared.system, &owner, &path)
                .await
                .map_err(client_error)?
                .cancel_pairing()
                .await
                // DoesNotExist, which means that it just ended, is NotFound.
                .map_err(client_error);
        }
        if self.shared.prompts.end(&path) {
            return self.hang_up(&path).await;
        }
        Err(none())
    }

    async fn connect(&self, address: &str) -> Result<()> {
        let target = self.target(&Address::parse(address)?)?;
        match self.device(&target).await?.connect().await {
            Err(error) if bluez::is(&error, "AlreadyConnected") => Ok(()),
            result => result.map_err(|error| self.explain(error)),
        }
    }

    async fn disconnect(&self, address: &str) -> Result<()> {
        let target = self.target(&Address::parse(address)?)?;
        match self.device(&target).await?.disconnect().await {
            Err(error) if bluez::is(&error, "NotConnected") => Ok(()),
            result => result.map_err(client_error),
        }
    }

    async fn remove(&self, address: &str) -> Result<()> {
        let target = self.target(&Address::parse(address)?)?;
        let path = zbus::ObjectPath::try_from(target.path.as_str())
            .map_err(|error| Error::Failed(error.to_string()))?;
        bluez::adapter(&self.shared.system, &target.owner, &target.adapter)
            .await
            .map_err(client_error)?
            .remove_device(&path)
            .await
            .map_err(client_error)
    }

    async fn answer_pairing(&self, address: &str, accept: bool, code: &str) -> Result<()> {
        let address = Address::parse(address)?;
        let path = self
            .path(&address)
            .ok_or_else(|| Error::NotFound(format!("{address} has no open pairing request")))?;
        match self.shared.prompts.answer(&path, accept, code)? {
            Effect::Answered | Effect::Nothing => Ok(()),
            Effect::Stop => {
                self.shared.pairings.decline(&path);
                self.cancel_pairing(address.as_str()).await
            }
        }
    }

    #[zbus(signal)]
    async fn pairing_requested(
        emitter: &SignalEmitter<'_>,
        address: &str,
        kind: &str,
        code: &str,
    ) -> zbus::Result<()>;

    #[zbus(signal)]
    async fn pairing_ended(emitter: &SignalEmitter<'_>, address: &str) -> zbus::Result<()>;
}

impl Bluetooth {
    /// Ends a pairing that the other device started and that shows a code.
    /// BlueZ has no other way to stop it.
    async fn hang_up(&self, path: &str) -> Result<()> {
        let owner = {
            let model = self.shared.model.borrow();
            model.device_at(path).and(model.owner.clone())
        };
        let Some(owner) = owner else {
            return Ok(());
        };
        let device = bluez::device(&self.shared.system, &owner, path)
            .await
            .map_err(client_error)?;
        match device.disconnect().await {
            Err(error) if bluez::is(&error, "NotConnected") => Ok(()),
            result => result.map_err(client_error),
        }
    }
}

fn caller(header: &Header<'_>) -> Result<OwnedUniqueName> {
    header
        .sender()
        .map(|name| name.to_owned().into())
        .ok_or_else(|| Error::Failed("the call has no sender".into()))
}

/// Announces new states. A burst of changes becomes one signal, and the first
/// change after a pause goes out at once.
pub async fn publish(shared: Arc<Shared>, emitter: SignalEmitter<'static>) {
    let mut model = shared.model.subscribe();
    model.mark_changed();
    while model.changed().await.is_ok() {
        let new = model.borrow_and_update().state();
        let old = shared.state.send_replace(new.clone());
        if old == new {
            continue;
        }
        let mut changed = HashMap::new();
        let mut note = |name, differs, value| {
            if differs {
                changed.insert(name, value);
            }
        };
        let flag = |value: bool| dict::value(value).into();
        note(
            "Available",
            old.available != new.available,
            flag(new.available),
        );
        note("Enabled", old.enabled != new.enabled, flag(new.enabled));
        note(
            "Discoverable",
            old.discoverable != new.discoverable,
            flag(new.discoverable),
        );
        note(
            "Discovering",
            old.discovering != new.discovering,
            flag(new.discovering),
        );
        let differs = old.devices != new.devices;
        note("Devices", differs, dict::value(new.devices).into());
        let sent = fdo::Properties::properties_changed(
            &emitter,
            InterfaceName::from_static_str_unchecked(INTERFACE),
            changed,
            Cow::Borrowed(&[]),
        );
        log_failure(sent).await;
        tokio::time::sleep(shared.timing.pause).await;
    }
}

/// Announces prompts in the order in which they opened and closed.
pub async fn announce(mut events: mpsc::UnboundedReceiver<Event>, emitter: SignalEmitter<'static>) {
    while let Some(event) = events.recv().await {
        match event {
            Event::Requested {
                address,
                kind,
                code,
            } => {
                log_failure(Bluetooth::pairing_requested(
                    &emitter,
                    address.as_str(),
                    kind.as_str(),
                    &code,
                ))
                .await;
            }
            Event::Ended(address) => {
                log_failure(Bluetooth::pairing_ended(&emitter, address.as_str())).await;
            }
        }
    }
}

async fn log_failure(sent: impl Future<Output = zbus::Result<()>>) {
    if let Err(error) = sent.await {
        tracing::warn!(%error, "cannot send a signal");
    }
}
