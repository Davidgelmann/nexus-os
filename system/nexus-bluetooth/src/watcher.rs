//! Follows BlueZ: its start and end, its objects and their properties.
//!
//! All signals of BlueZ come through one stream, so that they are applied in
//! the order in which it sent them. The loop never waits for a reply, because
//! a full stream would block the whole connection, replies included.

use std::num::NonZeroUsize;
use std::sync::Arc;
use std::time::Duration;

use futures_util::StreamExt;
use nexus_core::{Error, Result};
use tokio::sync::mpsc;
use zbus::fdo::{DBusProxy, ManagedObjects, NameOwnerChangedStream, ObjectManagerProxy};
use zbus::names::OwnedUniqueName;
use zbus::{MatchRule, Message, MessageStream, OwnedObjectPath, message};

use crate::Shared;
use crate::address::Address;
use crate::model::{Interfaces, Model, Properties};
use crate::{agent, bluez, discovery};

/// Room for bursts, such as many devices found at once.
const QUEUE: usize = 256;
const ATTEMPTS: u32 = 5;
const RETRY: Duration = Duration::from_secs(1);

type Snapshot = (OwnedUniqueName, ManagedObjects);

pub struct Watcher {
    shared: Arc<Shared>,
    signals: MessageStream,
    owners: NameOwnerChangedStream,
    owner: Option<OwnedUniqueName>,
    /// Signals that came before the list of objects. `None` once it is there.
    waiting: Option<Vec<Message>>,
    snapshots: (
        mpsc::UnboundedSender<Snapshot>,
        mpsc::UnboundedReceiver<Snapshot>,
    ),
}

impl Watcher {
    /// Subscribes to everything, so that no change after this is missed.
    pub async fn new(shared: Arc<Shared>) -> Result<Self> {
        let rule = MatchRule::builder()
            .msg_type(message::Type::Signal)
            .sender(bluez::NAME)
            .build()
            .map_err(Error::from_service)?;
        let signals = MessageStream::for_match_rule(rule, &shared.system, NonZeroUsize::new(QUEUE))
            .await
            .map_err(Error::from_service)?;
        let bus = DBusProxy::new(&shared.system)
            .await
            .map_err(Error::from_service)?;
        let owners = bus
            .receive_name_owner_changed_with_args(&[(0, bluez::NAME)])
            .await
            .map_err(Error::from_service)?;
        let mut watcher = Self {
            shared,
            signals,
            owners,
            owner: None,
            waiting: None,
            snapshots: mpsc::unbounded_channel(),
        };
        // No owner is normal: BlueZ only runs while there is an adapter.
        let name = bluez::NAME
            .try_into()
            .map_err(|error: zbus::Error| Error::from_service(error))?;
        watcher.set_owner(bus.get_name_owner(name).await.ok());
        Ok(watcher)
    }

    pub async fn run(mut self) {
        loop {
            tokio::select! {
                Some(change) = self.owners.next() => {
                    if let Ok(change) = change.args() {
                        let owner = change.new_owner().as_ref().map(|name| name.to_owned().into());
                        self.set_owner(owner);
                    }
                }
                Some(message) = self.signals.next() => {
                    if let Ok(message) = message {
                        self.receive(message);
                    }
                }
                Some((owner, objects)) = self.snapshots.1.recv() => self.load(&owner, objects),
                () = self.shared.released.notified() => {
                    if let Some(owner) = self.owner.clone() {
                        tracing::info!("BlueZ released the pairing agent");
                        tokio::spawn(register(self.shared.clone(), owner));
                    }
                }
                else => {
                    tracing::warn!("the system bus is gone");
                    self.set_owner(None);
                    return;
                }
            }
        }
    }

    /// Starts over with another daemon or none.
    fn set_owner(&mut self, owner: Option<OwnedUniqueName>) {
        if self.owner == owner {
            return;
        }
        self.owner.clone_from(&owner);
        self.shared.model.send_replace(Model::new(owner.clone()));
        self.shared.prompts.end_all();
        tokio::spawn(refresh_discovery(self.shared.clone()));
        self.waiting = None;
        if let Some(owner) = owner {
            tracing::info!("BlueZ is running");
            self.waiting = Some(Vec::new());
            tokio::spawn(connect(
                self.shared.clone(),
                owner,
                self.snapshots.0.clone(),
            ));
        } else {
            tracing::info!("BlueZ is not running");
        }
    }

    fn receive(&mut self, message: Message) {
        // The stream also has signals of other services on this connection.
        let from_bluez = {
            let header = message.header();
            header.sender().map(|name| name.as_str())
                == self.owner.as_ref().map(|name| name.as_str())
        };
        if !from_bluez {
            return;
        }
        match &mut self.waiting {
            Some(waiting) => {
                if changes_model(&message) {
                    waiting.push(message);
                }
            }
            None => self.apply(&[message]),
        }
    }

    fn load(&mut self, owner: &OwnedUniqueName, objects: ManagedObjects) {
        if self.owner.as_ref() != Some(owner) {
            return;
        }
        self.shared.model.send_modify(|model| {
            for (path, interfaces) in objects {
                let interfaces: Interfaces = interfaces
                    .into_iter()
                    .map(|(name, properties)| (name.to_string(), properties))
                    .collect();
                model.add(path.as_str(), &interfaces);
            }
        });
        let waiting = self.waiting.take().unwrap_or_default();
        self.apply(&waiting);
    }

    fn apply(&self, messages: &[Message]) {
        let before = self
            .shared
            .model
            .borrow()
            .powered_adapter()
            .map(str::to_owned);
        self.shared.model.send_if_modified(|model| {
            messages
                .iter()
                .fold(false, |changed, message| match apply(model, message) {
                    Ok(applied) => applied || changed,
                    Err(error) => {
                        tracing::warn!(%error, "cannot read a signal of BlueZ");
                        changed
                    }
                })
        });
        let model = self.shared.model.borrow();
        if model.powered_adapter() != before.as_deref() {
            tokio::spawn(refresh_discovery(self.shared.clone()));
        }
        for message in messages {
            if let Some(path) = device_path(message)
                && let Some(address) = Address::from_path(&path)
            {
                self.shared
                    .prompts
                    .observe(&address, model.device_at(&path));
            }
        }
    }
}

fn changes_model(message: &Message) -> bool {
    let header = message.header();
    matches!(
        header.member().map(|name| name.as_str()),
        Some("InterfacesAdded" | "InterfacesRemoved" | "PropertiesChanged")
    )
}

/// The object that a signal is about.
fn device_path(message: &Message) -> Option<String> {
    let header = message.header();
    match header.member()?.as_str() {
        "InterfacesAdded" => {
            let (path, _): (OwnedObjectPath, Interfaces) = message.body().deserialize().ok()?;
            Some(path.as_str().to_owned())
        }
        "InterfacesRemoved" => {
            let (path, _): (OwnedObjectPath, Vec<String>) = message.body().deserialize().ok()?;
            Some(path.as_str().to_owned())
        }
        _ => Some(header.path()?.as_str().to_owned()),
    }
}

fn apply(model: &mut Model, message: &Message) -> zbus::Result<bool> {
    let header = message.header();
    let body = message.body();
    match (
        header.interface().map(|name| name.as_str()),
        header.member().map(|name| name.as_str()),
    ) {
        (Some("org.freedesktop.DBus.ObjectManager"), Some("InterfacesAdded")) => {
            let (path, interfaces): (OwnedObjectPath, Interfaces) = body.deserialize()?;
            model.add(path.as_str(), &interfaces);
        }
        (Some("org.freedesktop.DBus.ObjectManager"), Some("InterfacesRemoved")) => {
            let (path, interfaces): (OwnedObjectPath, Vec<String>) = body.deserialize()?;
            model.remove(path.as_str(), &interfaces);
        }
        (Some("org.freedesktop.DBus.Properties"), Some("PropertiesChanged")) => {
            let Some(path) = header.path() else {
                return Ok(false);
            };
            let (interface, changed, invalidated): (String, Properties, Vec<String>) =
                body.deserialize()?;
            model.change(path.as_str(), &interface, &changed, &invalidated);
        }
        _ => return Ok(false),
    }
    Ok(true)
}

async fn refresh_discovery(shared: Arc<Shared>) {
    discovery::refresh(&shared).await;
}

/// Reads all objects of a new daemon and registers the agent.
async fn connect(
    shared: Arc<Shared>,
    owner: OwnedUniqueName,
    snapshots: mpsc::UnboundedSender<Snapshot>,
) {
    for attempt in 1..=ATTEMPTS {
        match objects(&shared, &owner).await {
            Ok(objects) => {
                // The receiver only closes when the service stops.
                let _ = snapshots.send((owner.clone(), objects));
                return register(shared, owner).await;
            }
            Err(error) => {
                if shared.model.borrow().owner.as_ref() != Some(&owner) {
                    return;
                }
                tracing::warn!(%error, attempt, "cannot read the objects of BlueZ");
                tokio::time::sleep(RETRY).await;
            }
        }
    }
}

async fn objects(shared: &Shared, owner: &OwnedUniqueName) -> zbus::Result<ManagedObjects> {
    let manager = ObjectManagerProxy::builder(&shared.system)
        .destination(owner.clone())
        .path("/")
        .build()
        .await?;
    Ok(manager.get_managed_objects().await?)
}

async fn register(shared: Arc<Shared>, owner: OwnedUniqueName) {
    match agent::register(&shared, &owner).await {
        Ok(()) => tracing::info!("registered the pairing agent"),
        // A daemon that is stopping releases its agents first.
        Err(error) if shared.model.borrow().owner.as_ref() != Some(&owner) => {
            tracing::debug!(%error, "BlueZ stopped");
        }
        Err(error) => tracing::warn!(%error, "cannot register the pairing agent"),
    }
}
