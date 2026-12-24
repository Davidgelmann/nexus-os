//! The interface on the session bus.

use std::borrow::Cow;
use std::collections::HashMap;
use std::future::Future;
use std::sync::Arc;
use std::time::Duration;

use nexus_core::{Dict, Error, Result, dict};
use tokio::sync::mpsc;
use zbus::message::Header;
use zbus::names::{InterfaceName, OwnedUniqueName};
use zbus::object_server::SignalEmitter;
use zbus::{fdo, interface};

use crate::address::Address;
use crate::bluez::{self, DeviceProxy, client_error};
use crate::model::State;
use crate::prompts::{Effect, Event};
use crate::{Shared, discovery, no_adapter};

pub const PATH: &str = "/io/github/davidgelmann/Nexus1/Bluetooth";
const INTERFACE: &str = "io.github.davidgelmann.Nexus1.Bluetooth";
/// A setter waits this long until BlueZ reports the new value.
const SETTLE: Duration = Duration::from_secs(2);

pub struct Bluetooth {
    shared: Arc<Shared>,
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
        Self { shared }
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
    async fn settle(&self, reached: impl Fn(&State) -> bool) {
        let mut state = self.shared.state.subscribe();
        let wait = state.wait_for(|state| reached(state));
        if tokio::time::timeout(SETTLE, wait).await.is_err() {
            tracing::warn!("BlueZ did not report a new value");
        }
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
    async fn set_enabled(&self, value: bool) -> Result<()> {
        let (owner, adapters) = {
            let model = self.shared.model.borrow();
            let (Some(owner), Some(adapter)) = (&model.owner, model.adapter()) else {
                return Err(no_adapter());
            };
            let adapters = if value {
                vec![adapter.to_owned()]
            } else {
                // Another adapter that stays on would take over at once.
                model.powered_adapters()
            };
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
        self.settle(|state| state.enabled == value).await;
        Ok(())
    }

    #[zbus(property)]
    async fn discoverable(&self) -> bool {
        self.shared.state.borrow().discoverable
    }

    #[zbus(property)]
    async fn set_discoverable(&self, value: bool) -> Result<()> {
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
        self.settle(|state| state.discoverable == value).await;
        Ok(())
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
        let pairing = self.shared.pairings.start(&address, &self.shared.prompts)?;
        match device.pair().await {
            Err(error) if bluez::is(&error, "AlreadyExists") => {}
            Err(error) => {
                return Err(if pairing.declined() {
                    Error::Cancelled("the person refused the pairing".into())
                } else {
                    self.explain(error)
                });
            }
            Ok(()) => tracing::info!(%address, "paired"),
        }
        if !target.trusted {
            device.set_trusted(true).await.map_err(client_error)?;
        }
        pairing.finish(true);
        Ok(())
    }

    async fn cancel_pairing(&self, address: &str) -> Result<()> {
        let address = Address::parse(address)?;
        if self.shared.pairings.is_running(&address) {
            let target = self.target(&address)?;
            return match self.device(&target).await?.cancel_pairing().await {
                // It ended in the meantime.
                Err(error) if bluez::is(&error, "DoesNotExist") => Ok(()),
                result => result.map_err(client_error),
            };
        }
        // BlueZ must not be asked now: without a running pairing, its
        // CancelPairing removes the keys of a paired device.
        if self.shared.prompts.end(&address) {
            return self.hang_up(&address).await;
        }
        Err(Error::NotFound(format!("{address} is not being paired")))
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
        match self.shared.prompts.answer(&address, accept, code)? {
            Effect::Answered | Effect::Nothing => Ok(()),
            Effect::Stop => {
                self.shared.pairings.decline(&address);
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
    async fn hang_up(&self, address: &Address) -> Result<()> {
        let Ok(target) = self.target(address) else {
            return Ok(());
        };
        match self.device(&target).await?.disconnect().await {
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
