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
use crate::model::{Interfaces, Model, Properties};
use crate::{agent, bluez, discovery};

/// Room for bursts, such as many devices found at once.
const QUEUE: usize = 256;
/// The most signals to keep while the list of objects is on its way. With more,
/// it is asked for again.
const WAITING: usize = 4096;
/// BlueZ answers the list of objects at once, unless it hangs.
const REPLY: Duration = Duration::from_secs(30);

/// A request for all objects of the running daemon.
#[derive(Default)]
struct Loading {
    id: u64,
    failures: u32,
    /// Signals that came before the list.
    waiting: Vec<Message>,
}

type Reply = (u64, zbus::Result<ManagedObjects>);

pub struct Watcher {
    shared: Arc<Shared>,
    signals: MessageStream,
    owners: NameOwnerChangedStream,
    owner: Option<OwnedUniqueName>,
    /// `None` once the list of objects is there.
    loading: Option<Loading>,
    last_request: u64,
    replies: (mpsc::Sender<Reply>, mpsc::Receiver<Reply>),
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
            loading: None,
            last_request: 0,
            replies: mpsc::channel(1),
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
                Some((id, objects)) = self.replies.1.recv() => self.finish(id, objects),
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
        self.loading = None;
        if owner.is_some() {
            tracing::info!("BlueZ is running");
            self.request(0);
        } else {
            tracing::info!("BlueZ is not running");
        }
    }

    /// Asks for all objects, after a pause if that failed before. It goes on
    /// until it works or BlueZ stops.
    fn request(&mut self, failures: u32) {
        let Some(owner) = self.owner.clone() else {
            return;
        };
        self.last_request += 1;
        let id = self.last_request;
        // Earlier signals are not needed: the next list includes them.
        self.loading = Some(Loading {
            id,
            failures,
            waiting: Vec::new(),
        });
        let (shared, replies) = (self.shared.clone(), self.replies.0.clone());
        tokio::spawn(async move {
            if failures > 0 {
                tokio::time::sleep(shared.timing.backoff(failures)).await;
            }
            if !is_owner(&shared, &owner) {
                return;
            }
            let objects = tokio::time::timeout(REPLY, objects(&shared, &owner))
                .await
                .unwrap_or_else(|_| Err(zbus::Error::Failure("there is no answer".into())));
            // The receiver only closes when the service stops.
            let _ = replies.send((id, objects)).await;
        });
    }

    fn finish(&mut self, id: u64, objects: zbus::Result<ManagedObjects>) {
        let Some(loading) = self.loading.take_if(|loading| loading.id == id) else {
            return;
        };
        match objects {
            Ok(objects) => {
                self.load(objects, &loading.waiting);
                if let Some(owner) = self.owner.clone() {
                    tokio::spawn(register(self.shared.clone(), owner));
                }
            }
            Err(error) => {
                let failures = loading.failures.saturating_add(1);
                tracing::warn!(%error, failures, "cannot read the objects of BlueZ");
                self.request(failures);
            }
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
        let Some(loading) = &mut self.loading else {
            return self.apply(&[message]);
        };
        if !changes_model(&message) {
            return;
        }
        loading.waiting.push(message);
        if loading.waiting.len() > WAITING {
            let failures = loading.failures.saturating_add(1);
            tracing::warn!("BlueZ sends signals but no list of its objects");
            self.request(failures);
        }
    }

    fn load(&mut self, objects: ManagedObjects, waiting: &[Message]) {
        self.shared.model.send_modify(|model| {
            for (path, interfaces) in objects {
                let interfaces: Interfaces = interfaces
                    .into_iter()
                    .map(|(name, properties)| (name.to_string(), properties))
                    .collect();
                model.add(path.as_str(), &interfaces);
            }
        });
        // The list itself can have a new adapter, without any signal.
        tokio::spawn(refresh_discovery(self.shared.clone()));
        self.apply(waiting);
    }

    fn apply(&self, messages: &[Message]) {
        // An adapter that went off and on again in one go has another epoch.
        let adapter = |model: &Model| {
            let (path, epoch) = model.search_adapter()?;
            Some((path.to_owned(), epoch, model.powered_adapter().is_some()))
        };
        let before = adapter(&self.shared.model.borrow());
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
        if adapter(&model) != before {
            tokio::spawn(refresh_discovery(self.shared.clone()));
        }
        for message in messages {
            if let Some(path) = device_path(message) {
                self.shared.prompts.observe(&path, model.device_at(&path));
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

fn is_owner(shared: &Shared, owner: &OwnedUniqueName) -> bool {
    shared.model.borrow().owner.as_ref() == Some(owner)
}

async fn objects(shared: &Shared, owner: &OwnedUniqueName) -> zbus::Result<ManagedObjects> {
    let manager = ObjectManagerProxy::builder(&shared.system)
        .destination(owner.clone())
        .path("/")
        .build()
        .await?;
    Ok(manager.get_managed_objects().await?)
}

/// Registers the agent. It goes on until that works or BlueZ stops.
async fn register(shared: Arc<Shared>, owner: OwnedUniqueName) {
    let mut failures = 0;
    loop {
        match agent::register(&shared, &owner).await {
            Ok(()) => {
                tracing::info!("registered the pairing agent");
                return;
            }
            // A daemon that is stopping releases its agents first.
            Err(error) if !is_owner(&shared, &owner) => {
                tracing::debug!(%error, "BlueZ stopped");
                return;
            }
            Err(error) => {
                failures += 1;
                tracing::warn!(%error, failures, "cannot register the pairing agent");
            }
        }
        tokio::time::sleep(shared.timing.backoff(failures)).await;
        if !is_owner(&shared, &owner) {
            return;
        }
    }
}
