//! Follows NetworkManager and announces what changed.

use std::collections::HashMap;
use std::future::Future;
use std::num::NonZeroUsize;
use std::pin::Pin;
use std::sync::Arc;
use std::time::Duration;

use futures_util::StreamExt;
use futures_util::stream::FuturesUnordered;
use nexus_core::{Dict, Result};
use tokio::time::Instant;
use zbus::fdo::{ManagedObjects, ObjectManagerProxy, Properties};
use zbus::names::InterfaceName;
use zbus::object_server::SignalEmitter;
use zbus::proxy::CacheProperties;
use zbus::{Connection, MatchRule, Message, MessageStream, OwnedObjectPath, message};

use crate::model::{Model, Profile, Snapshot};
use crate::nm::{self, Settings};
use crate::service::{NAME, Shared};

/// Changes come in groups, for example a whole scan. This is short enough to
/// feel immediate.
const COALESCE: Duration = Duration::from_millis(100);
/// Signal strengths change all the time, and nobody needs each value.
const STRENGTH_INTERVAL: Duration = Duration::from_secs(3);
/// NetworkManager is there but does not answer properly.
const RETRY: Duration = Duration::from_secs(2);
/// zbus stops reading the bus while a queue is full, so leave room for a scan
/// with many networks.
const QUEUE: NonZeroUsize = NonZeroUsize::new(1024).unwrap();

type Work = Pin<Box<dyn Future<Output = Loaded> + Send>>;

/// The result of a call that ran next to the main loop.
enum Loaded {
    Objects(ManagedObjects),
    Profile {
        path: String,
        request: u64,
        settings: zbus::Result<Settings>,
    },
}

pub struct Watcher {
    shared: Arc<Shared>,
    emitter: SignalEmitter<'static>,
    owners: MessageStream,
    signals: MessageStream,
    /// The unique bus name of the running NetworkManager.
    owner: Option<String>,
    /// Signals that arrived before the list of all objects.
    early: Option<Vec<Message>>,
    work: FuturesUnordered<Work>,
    /// The newest request for the settings of each profile.
    requests: HashMap<String, u64>,
    last_request: u64,
    /// When to look for changes to announce.
    due: Option<Instant>,
    strength_sent: Option<Instant>,
}

/// The owner changes of NetworkManager's bus name.
pub async fn owner_changes(system: &Connection) -> zbus::Result<MessageStream> {
    let rule = MatchRule::builder()
        .msg_type(message::Type::Signal)
        .sender("org.freedesktop.DBus")
        .interface("org.freedesktop.DBus")
        .member("NameOwnerChanged")
        .add_arg(nm::SERVICE)
        .build()?;
    MessageStream::for_match_rule(rule, system, None).await
}

/// The new owner in a `NameOwnerChanged` signal, or `None` if there is none.
pub fn new_owner(message: &Message) -> Option<String> {
    let body = message.body();
    let (_, _, new) = body.deserialize::<(&str, &str, &str)>().ok()?;
    (!new.is_empty()).then(|| new.to_owned())
}

impl Watcher {
    pub async fn new(shared: Arc<Shared>, emitter: SignalEmitter<'static>) -> Result<Self> {
        let system = &shared.system;
        // Listen first, so that nothing gets lost between the steps.
        let owners = owner_changes(system).await?;
        let rule = MatchRule::builder()
            .msg_type(message::Type::Signal)
            .sender(nm::SERVICE)
            .path_namespace(nm::ROOT)
            .build()?;
        let signals = MessageStream::for_match_rule(rule, system, Some(QUEUE)).await?;
        let owner = zbus::fdo::DBusProxy::new(system)
            .await?
            .get_name_owner(nm::SERVICE.try_into()?)
            .await
            .ok()
            .map(|name| name.to_string());
        let mut watcher = Self {
            shared,
            emitter,
            owners,
            signals,
            owner: None,
            early: None,
            work: FuturesUnordered::new(),
            requests: HashMap::new(),
            last_request: 0,
            due: None,
            strength_sent: None,
        };
        watcher.set_owner(owner);
        Ok(watcher)
    }

    /// True if NetworkManager was there when the watcher started.
    pub fn has_owner(&self) -> bool {
        self.owner.is_some()
    }

    pub async fn run(mut self) {
        loop {
            let due = self.due.unwrap_or_else(Instant::now);
            tokio::select! {
                message = self.owners.next() => match message {
                    Some(Ok(message)) => self.set_owner(new_owner(&message)),
                    Some(Err(_)) => {}
                    None => break,
                },
                message = self.signals.next() => match message {
                    Some(Ok(message)) => self.receive(message),
                    Some(Err(_)) => {}
                    None => break,
                },
                Some(loaded) = self.work.next() => self.finish(loaded),
                () = tokio::time::sleep_until(due), if self.due.is_some() => {
                    self.due = None;
                    self.publish().await;
                }
            }
        }
        tracing::error!("the connection to the system bus is lost");
        self.set_owner(None);
        self.publish().await;
    }

    fn schedule(&mut self) {
        // A pending look can be seconds away, when only strengths were waiting.
        // This change can be more than a strength, so it must not wait for that.
        let soon = Instant::now() + COALESCE;
        self.due = Some(self.due.map_or(soon, |due| due.min(soon)));
    }

    fn set_owner(&mut self, owner: Option<String>) {
        if owner == self.owner {
            return;
        }
        match &owner {
            Some(_) => tracing::info!("NetworkManager is available"),
            None => tracing::info!("NetworkManager is not running"),
        }
        self.owner = owner;
        // Answers to the calls that still run belong to the old owner.
        self.work.clear();
        self.requests.clear();
        self.early = None;
        *self.shared.model() = None;
        if self.owner.is_some() {
            self.early = Some(Vec::new());
            let system = self.shared.system.clone();
            self.work.push(Box::pin(load_objects(system)));
        }
        self.schedule();
    }

    fn receive(&mut self, message: Message) {
        // zbus cannot check the sender, and a signal can be from the
        // NetworkManager before a restart.
        let sender = message.header().sender().map(|name| name.to_string());
        if sender != self.owner {
            return;
        }
        match &mut self.early {
            Some(early) => early.push(message),
            None => self.apply(&message),
        }
    }

    fn finish(&mut self, loaded: Loaded) {
        match loaded {
            Loaded::Objects(objects) => {
                let mut model = Model::default();
                for (path, interfaces) in objects {
                    let interfaces = interfaces
                        .into_iter()
                        .map(|(name, properties)| (name.to_string(), properties))
                        .collect();
                    model.add(path.to_string(), interfaces);
                }
                let profiles: Vec<_> = model
                    .with_interface(nm::PROFILE)
                    .into_iter()
                    .map(str::to_owned)
                    .collect();
                *self.shared.model() = Some(model);
                for path in profiles {
                    self.load_profile(path);
                }
                // Some of these are older than the list. That is harmless: all
                // of them in order lead to the newest state again.
                for message in self.early.take().unwrap_or_default() {
                    self.apply(&message);
                }
            }
            Loaded::Profile {
                path,
                request,
                settings,
            } => {
                if self.requests.get(&path) != Some(&request) {
                    return;
                }
                self.requests.remove(&path);
                if let Some(model) = self.shared.model().as_mut() {
                    match settings {
                        Ok(settings) => {
                            model.set_profile(path, Profile::from_settings(&settings));
                        }
                        Err(error) => {
                            // It was deleted, or belongs to another user.
                            tracing::debug!(%error, path, "cannot read a profile");
                            model.remove_profile(&path);
                        }
                    }
                }
            }
        }
        self.schedule();
    }

    fn load_profile(&mut self, path: String) {
        self.last_request += 1;
        let request = self.last_request;
        self.requests.insert(path.clone(), request);
        let system = self.shared.system.clone();
        self.work.push(Box::pin(async move {
            let settings = async { nm::profile(&system, &path).await?.get_settings().await }.await;
            Loaded::Profile {
                path,
                request,
                settings,
            }
        }));
    }

    fn apply(&mut self, message: &Message) {
        match self.try_apply(message) {
            Ok(true) => self.schedule(),
            Ok(false) => {}
            Err(error) => tracing::warn!(%error, ?message, "cannot read a signal"),
        }
    }

    /// Returns whether the signal can matter.
    fn try_apply(&mut self, message: &Message) -> zbus::Result<bool> {
        let header = message.header();
        let (Some(path), Some(interface), Some(member)) =
            (header.path(), header.interface(), header.member())
        else {
            return Ok(false);
        };
        let body = message.body();
        let mut changed_profile = None;
        if let Some(model) = self.shared.model().as_mut() {
            match (interface.as_str(), member.as_str()) {
                ("org.freedesktop.DBus.Properties", "PropertiesChanged") => {
                    let (interface, changed, invalidated): (String, Dict, Vec<String>) =
                        body.deserialize()?;
                    model.change(path, &interface, changed, &invalidated);
                }
                ("org.freedesktop.DBus.ObjectManager", "InterfacesAdded") => {
                    let (path, interfaces): (OwnedObjectPath, HashMap<String, Dict>) =
                        body.deserialize()?;
                    if interfaces.contains_key(nm::PROFILE) {
                        changed_profile = Some(path.to_string());
                    }
                    model.add(path.to_string(), interfaces);
                }
                ("org.freedesktop.DBus.ObjectManager", "InterfacesRemoved") => {
                    let (path, interfaces): (OwnedObjectPath, Vec<String>) = body.deserialize()?;
                    model.remove(&path, &interfaces);
                }
                (nm::PROFILE, "Updated") => changed_profile = Some(path.to_string()),
                _ => return Ok(false),
            }
        }
        if let Some(path) = changed_profile {
            self.load_profile(path);
        }
        Ok(true)
    }

    async fn publish(&mut self) {
        let old = self.shared.snapshot.borrow().clone();
        if !old.available && self.owner.is_some() && !self.work.is_empty() {
            // Still starting. The end of the work schedules this again.
            return;
        }
        let new = self
            .shared
            .model()
            .as_ref()
            .map_or_else(Snapshot::default, Model::snapshot);
        if new.differs_only_in_strength(&old) {
            let next = self.strength_sent.map(|sent| sent + STRENGTH_INTERVAL);
            if let Some(next) = next.filter(|next| *next > Instant::now()) {
                self.due = Some(next);
                return;
            }
        }
        let changes = new.changes(&old);
        if changes.is_empty() {
            return;
        }
        if changes.contains_key("AccessPoints") || changes.contains_key("PrimaryStrength") {
            self.strength_sent = Some(Instant::now());
        }
        self.shared.snapshot.send_replace(new);
        let interface = InterfaceName::from_static_str_unchecked(NAME);
        let unread = std::borrow::Cow::Borrowed(&[][..]);
        if let Err(error) =
            Properties::properties_changed(&self.emitter, interface, changes, unread).await
        {
            tracing::warn!(%error, "cannot announce a change");
        }
    }
}

/// Asks for every object, until it works or the watcher drops the future.
async fn load_objects(system: Connection) -> Loaded {
    loop {
        let objects = async {
            ObjectManagerProxy::builder(&system)
                .destination(nm::SERVICE)
                .path(nm::ROOT)
                .cache_properties(CacheProperties::No)
                .build()
                .await?
                .get_managed_objects()
                .await
                .map_err(zbus::Error::from)
        };
        match objects.await {
            Ok(objects) => return Loaded::Objects(objects),
            Err(error) => tracing::warn!(%error, "cannot list the objects of NetworkManager"),
        }
        tokio::time::sleep(RETRY).await;
    }
}
