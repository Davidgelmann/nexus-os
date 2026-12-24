//! The `Network` object on the session bus.

use std::collections::HashMap;
use std::sync::{Arc, Mutex, MutexGuard, PoisonError};
use std::time::Duration;

use nexus_core::dict::value;
use nexus_core::{Context, Dict, Error, Result, bus};
use tokio::sync::{self, watch};
use zbus::message::Header;
use zbus::object_server::SignalEmitter;
use zbus::{Connection, ObjectPath, Variant, interface};

use crate::activation::{Activation, add_and_connect};
use crate::model::{ACTIVATED, Model, Snapshot, WifiTarget, object_paths};
use crate::nm::{self, Settings};
use crate::watcher::Watcher;
use crate::wifi::{self, Security};

pub const NAME: &str = "io.github.davidgelmann.Nexus1.Network";
/// How long `start` waits for the first values, so that clients which start
/// the service do not see an empty state first.
const FIRST_VALUES: Duration = Duration::from_secs(1);
/// How long a change of a switch may take to come back from NetworkManager.
const SWITCH: Duration = Duration::from_secs(5);
/// The most bytes that a network name can have.
const LONGEST_SSID: usize = 32;

/// What the watcher and the D-Bus object have in common.
pub struct Shared {
    pub system: Connection,
    /// The values that clients see.
    pub snapshot: watch::Sender<Snapshot>,
    /// `None` while NetworkManager is missing.
    model: Mutex<Option<Model>>,
}

impl Shared {
    pub fn model(&self) -> MutexGuard<'_, Option<Model>> {
        self.model.lock().unwrap_or_else(PoisonError::into_inner)
    }

    /// Reads the copy of NetworkManager's objects.
    fn read<T>(&self, read: impl FnOnce(&Model) -> T) -> Result<T> {
        self.model()
            .as_ref()
            .map(read)
            .ok_or_else(|| Error::NotAvailable("NetworkManager is not running".into()))
    }

    async fn wait_for(&self, limit: Duration, check: impl FnMut(&Snapshot) -> bool) {
        let mut snapshot = self.snapshot.subscribe();
        // A timeout only means that the clients hear about it later.
        let _ = tokio::time::timeout(limit, snapshot.wait_for(check)).await;
    }

    /// Waits until clients can read the new value of a switch. zbus sends the
    /// value to all of them after the setter, so it has to be there by then.
    async fn settle(&self, reached: impl Fn(&Snapshot) -> bool) -> Result<()> {
        let mut snapshot = self.snapshot.subscribe();
        let wait = snapshot.wait_for(|now| !now.available || reached(now));
        match tokio::time::timeout(SWITCH, wait).await {
            Ok(Ok(now)) if now.available => Ok(()),
            Ok(_) => Err(Error::NotAvailable("NetworkManager stopped".into())),
            Err(_) => Err(Error::Failed(
                "NetworkManager accepted the change but did not make it in time".into(),
            )),
        }
    }

    /// Asks NetworkManager for a switch. The copy can be a moment behind.
    async fn switch(&self, name: &str) -> Result<bool> {
        let value = async {
            nm::properties(&self.system, nm::MANAGER_PATH)
                .await?
                .get(nm::MANAGER, name)
                .await
        };
        bool::try_from(value.await.map_err(nm::error)?)
            .map_err(|error| Error::Failed(error.to_string()))
    }
}

/// Puts the service on the bus and starts watching the system.
pub async fn start(context: &Context) -> Result<()> {
    let shared = Arc::new(Shared {
        system: context.system.clone(),
        snapshot: watch::Sender::new(Snapshot::default()),
        model: Mutex::new(None),
    });
    let path = format!("{}/Network", bus::ROOT_PATH);
    let network = Network {
        shared: shared.clone(),
        networking: Turns::default(),
        wifi: Turns::default(),
    };
    context
        .session
        .object_server()
        .at(path.as_str(), network)
        .await?;
    let emitter = SignalEmitter::new(&context.session, path)?;
    let watcher = Watcher::new(shared.clone(), emitter).await?;
    let has_owner = watcher.has_owner();
    tokio::spawn(watcher.run());
    if has_owner {
        shared.wait_for(FIRST_VALUES, |now| now.available).await;
    }
    Ok(())
}

/// Lets the requests for one switch take turns, so that the last one wins.
#[derive(Default)]
struct Turns {
    /// Sender and serial number of the last request that had its turn. The lock
    /// serves its waiters in order.
    last: sync::Mutex<Option<(String, u32)>>,
}

impl Turns {
    /// Waits for the requests before this one. `None` means that the same
    /// client has already asked again: zbus runs each call in its own task, so
    /// two quick ones can get here in the wrong order.
    async fn wait(
        &self,
        header: Option<Header<'_>>,
    ) -> Option<sync::MutexGuard<'_, Option<(String, u32)>>> {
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

struct Network {
    shared: Arc<Shared>,
    networking: Turns,
    wifi: Turns,
}

// Every method takes `&self`: zbus would otherwise block the properties while
// a connection is being made.
#[interface(
    name = "io.github.davidgelmann.Nexus1.Network",
    introspection_docs = false
)]
impl Network {
    #[zbus(property)]
    fn available(&self) -> bool {
        self.shared.snapshot.borrow().available
    }

    #[zbus(property)]
    fn state(&self) -> String {
        self.shared.snapshot.borrow().state.to_owned()
    }

    #[zbus(property)]
    fn connectivity(&self) -> String {
        self.shared.snapshot.borrow().connectivity.to_owned()
    }

    #[zbus(property)]
    fn primary_type(&self) -> String {
        self.shared.snapshot.borrow().primary_type.to_owned()
    }

    #[zbus(property)]
    fn primary_name(&self) -> String {
        self.shared.snapshot.borrow().primary_name.clone()
    }

    #[zbus(property)]
    fn primary_strength(&self) -> u8 {
        self.shared.snapshot.borrow().primary_strength
    }

    #[zbus(property)]
    fn networking_enabled(&self) -> bool {
        self.shared.snapshot.borrow().networking_enabled
    }

    #[zbus(property)]
    async fn set_networking_enabled(
        &self,
        enabled: bool,
        #[zbus(header)] header: Option<Header<'_>>,
    ) -> Result<()> {
        let Some(_turn) = self.networking.wait(header).await else {
            return Ok(());
        };
        self.shared.read(|_| ())?;
        // NetworkManager answers with an error if nothing would change.
        if self.shared.switch("NetworkingEnabled").await? != enabled {
            self.manager()
                .await?
                .enable(enabled)
                .await
                .map_err(nm::error)?;
        }
        self.shared
            .settle(|now| now.networking_enabled == enabled)
            .await
    }

    #[zbus(property)]
    fn wifi_available(&self) -> bool {
        self.shared.snapshot.borrow().wifi_available
    }

    #[zbus(property)]
    fn wifi_enabled(&self) -> bool {
        self.shared.snapshot.borrow().wifi_enabled
    }

    #[zbus(property)]
    async fn set_wifi_enabled(
        &self,
        enabled: bool,
        #[zbus(header)] header: Option<Header<'_>>,
    ) -> Result<()> {
        let Some(_turn) = self.wifi.wait(header).await else {
            return Ok(());
        };
        let (_, allowed) = self.shared.read(Model::wifi_switches)?;
        if enabled && !allowed {
            return Err(Error::NotAvailable(
                "Wi-Fi is turned off by a hardware switch".into(),
            ));
        }
        if self.shared.switch("WirelessEnabled").await? != enabled {
            nm::properties(&self.shared.system, nm::MANAGER_PATH)
                .await
                .map_err(nm::error)?
                .set(nm::MANAGER, "WirelessEnabled", &Variant::from(enabled))
                .await
                .map_err(nm::error)?;
        }
        self.shared.settle(|now| now.wifi_enabled == enabled).await
    }

    #[zbus(property)]
    fn access_points(&self) -> Vec<Dict> {
        self.shared.snapshot.borrow().access_points()
    }

    #[zbus(property)]
    fn connections(&self) -> Vec<Dict> {
        self.shared.snapshot.borrow().connections()
    }

    #[zbus(property)]
    fn devices(&self) -> Vec<Dict> {
        self.shared.snapshot.borrow().devices()
    }

    async fn scan_wifi(&self) -> Result<()> {
        let mut result = Ok(());
        let mut started = false;
        for device in self.wifi_devices()? {
            let scan = async {
                nm::wireless(&self.shared.system, &device)
                    .await?
                    .request_scan(HashMap::new())
                    .await
            };
            match scan.await {
                Ok(()) => started = true,
                Err(error) => result = Err(nm::error(error)),
            }
        }
        // One adapter that scans is enough.
        if started { Ok(()) } else { result }
    }

    async fn connect_wifi(&self, ssid: &str, password: &str, hidden: bool) -> Result<()> {
        if ssid.is_empty() {
            return Err(Error::InvalidArgument("the network name is empty".into()));
        }
        let devices = self.wifi_devices()?;
        let target = self.shared.read(|model| model.wifi_target(ssid))?;
        tracing::debug!(
            ssid,
            visible = target.radio.is_some(),
            saved = target.profile.is_some(),
            "joining a Wi-Fi network"
        );
        if target.active && password.is_empty() {
            return Ok(());
        }
        let result = match &target.profile {
            Some(profile) => self.join_saved(profile, &target, password, hidden).await,
            None => {
                self.join_new(ssid, &target, password, hidden, &devices)
                    .await
            }
        };
        if let Err(error) = &result {
            tracing::debug!(ssid, %error, "cannot join the Wi-Fi network");
        }
        result
    }

    async fn activate_connection(&self, uuid: &str) -> Result<()> {
        let profile = self.profile_path(uuid).await?;
        if !self.active_paths(uuid).await?.is_empty() {
            return Ok(());
        }
        self.activate(&profile, &nm::no_object(), &nm::no_object())
            .await
    }

    async fn deactivate_connection(&self, uuid: &str) -> Result<()> {
        self.profile_path(uuid).await?;
        let manager = self.manager().await?;
        for active in self.connection_paths(uuid).await? {
            manager
                .deactivate_connection(&object_path(&active.0)?)
                .await
                .map_err(nm::error)?;
        }
        Ok(())
    }

    async fn forget_connection(&self, uuid: &str) -> Result<()> {
        let path = self.profile_path(uuid).await?;
        self.profile(&path).await?.delete().await.map_err(nm::error)
    }

    async fn set_autoconnect(&self, uuid: &str, enabled: bool) -> Result<()> {
        let path = self.profile_path(uuid).await?;
        let profile = self.profile(&path).await?;
        let mut settings = profile.get_settings().await.map_err(nm::error)?;
        settings
            .entry("connection".to_owned())
            .or_default()
            .insert("autoconnect".to_owned(), value(enabled));
        // The settings come without secrets. NetworkManager keeps the ones it
        // has when an update brings none.
        profile
            .update2(&settings, 0, HashMap::new())
            .await
            .map_err(nm::error)?;
        Ok(())
    }
}

impl Network {
    async fn manager(&self) -> Result<nm::ManagerProxy<'static>> {
        nm::manager(&self.shared.system).await.map_err(nm::error)
    }

    async fn profile(&self, path: &str) -> Result<nm::ProfileProxy<'static>> {
        nm::profile(&self.shared.system, path)
            .await
            .map_err(nm::error)
    }

    /// The Wi-Fi adapters, or an error if they cannot be used now.
    fn wifi_devices(&self) -> Result<Vec<String>> {
        let (devices, (enabled, allowed)) = self.shared.read(|model| {
            let devices: Vec<_> = model.wifi_devices().into_iter().map(Into::into).collect();
            (devices, model.wifi_switches())
        })?;
        if devices.is_empty() {
            return Err(Error::NotAvailable("there is no Wi-Fi adapter".into()));
        }
        if !enabled || !allowed {
            return Err(Error::NotAvailable("Wi-Fi is turned off".into()));
        }
        Ok(devices)
    }

    /// Asks NetworkManager itself, so that a profile which is only just saved
    /// is found too.
    async fn profile_path(&self, uuid: &str) -> Result<String> {
        let is_uuid = !uuid.is_empty()
            && uuid.len() <= 40
            && uuid
                .bytes()
                .all(|byte| byte.is_ascii_hexdigit() || byte == b'-');
        if !is_uuid {
            return Err(Error::InvalidArgument("this is not a UUID".into()));
        }
        self.shared.read(|_| ())?;
        match nm::profile_by_uuid(&self.shared.system, uuid).await {
            Ok(path) => Ok(path.to_string()),
            Err(error) => match nm::error(error) {
                Error::Failed(_) => Err(Error::NotFound(format!("no saved connection {uuid}"))),
                error => Err(error),
            },
        }
    }

    /// The active connections of a profile and their states. This also asks
    /// NetworkManager: the copy can be a moment behind.
    async fn connection_paths(&self, uuid: &str) -> Result<Vec<(String, u32)>> {
        let system = &self.shared.system;
        let active = nm::properties(system, nm::MANAGER_PATH)
            .await
            .map_err(nm::error)?
            .get(nm::MANAGER, "ActiveConnections")
            .await
            .map_err(nm::error)?;
        let mut found = Vec::new();
        for path in object_paths(&active) {
            let properties = async {
                nm::properties(system, path)
                    .await?
                    .get_all(nm::ACTIVE)
                    .await
            };
            // It can end between the two calls.
            let Ok(properties) = properties.await else {
                continue;
            };
            let has_uuid = properties
                .get("Uuid")
                .and_then(|value| <&str>::try_from(value).ok())
                .is_some_and(|value| value == uuid);
            if has_uuid {
                let state = properties
                    .get("State")
                    .and_then(|value| u32::try_from(value).ok())
                    .unwrap_or_default();
                found.push((path.to_owned(), state));
            }
        }
        Ok(found)
    }

    async fn active_paths(&self, uuid: &str) -> Result<Vec<String>> {
        let paths = self.connection_paths(uuid).await?;
        Ok(paths
            .into_iter()
            .filter(|(_, state)| *state == ACTIVATED)
            .map(|(path, _)| path)
            .collect())
    }

    async fn activate(
        &self,
        profile: &str,
        device: &ObjectPath<'_>,
        radio: &ObjectPath<'_>,
    ) -> Result<()> {
        let manager = self.manager().await?;
        let mut activation = Activation::new(&self.shared.system)
            .await
            .map_err(nm::error)?;
        let active = activation
            .during(manager.activate_connection(&object_path(profile)?, device, radio))
            .await
            .map_err(nm::error)?;
        activation.wait(&active).await
    }

    async fn join_saved(
        &self,
        path: &str,
        target: &WifiTarget,
        password: &str,
        hidden: bool,
    ) -> Result<()> {
        // The network in range is not the one that was saved. Something that
        // protects less can be a trap. The person can still delete the profile.
        let changed = match (&target.radio, target.mismatch) {
            (Some(radio), Some(saved)) if radio.security.protection() < saved.protection() => {
                return Err(Error::Failed(
                    "the network in range has weaker security than the saved one, so it may be another network"
                        .into(),
                ));
            }
            (Some(radio), Some(_)) => {
                radio.security.check_password(password)?;
                Some(radio.security)
            }
            _ => None,
        };
        // Without this option, NetworkManager never searches for a network
        // that hides its name.
        let hidden = hidden && target.radio.is_none();
        if hidden || changed.is_some() || !password.is_empty() {
            let profile = self.profile(path).await?;
            let mut settings = profile.get_settings().await.map_err(nm::error)?;
            if hidden {
                wifi::set_hidden(&mut settings);
            }
            if changed.is_some() || !password.is_empty() {
                let security = changed.unwrap_or_else(|| Security::from_settings(&settings));
                security.check_password(password)?;
                wifi::set_password(&mut settings, security, password);
            }
            profile
                .update2(&settings, 0, HashMap::new())
                .await
                .map_err(nm::error)?;
        }
        let (device, radio) = match &target.radio {
            Some(radio) => (object_path(&radio.device)?, object_path(&radio.path)?),
            None => (nm::no_object(), nm::no_object()),
        };
        self.activate(path, &device, &radio).await
    }

    async fn join_new(
        &self,
        name: &str,
        target: &WifiTarget,
        password: &str,
        hidden: bool,
        devices: &[String],
    ) -> Result<()> {
        let profile: Settings;
        let (device, radio) = if let Some(radio) = &target.radio {
            radio.security.check_password(password)?;
            // The bytes of the radio, because the name may not show them all.
            profile = wifi::new_profile(name, &radio.ssid, radio.security, password, false);
            (object_path(&radio.device)?, object_path(&radio.path)?)
        } else if hidden {
            if name.len() > LONGEST_SSID {
                return Err(Error::InvalidArgument(
                    "a network name has at most 32 bytes".into(),
                ));
            }
            // Nothing is known about the network. NetworkManager uses WPA3 for
            // this kind of profile too, where the adapter can.
            let security = if password.is_empty() {
                Security::None
            } else {
                Security::Wpa
            };
            security.check_password(password)?;
            profile = wifi::new_profile(name, name.as_bytes(), security, password, true);
            let device = devices
                .first()
                .ok_or_else(|| Error::NotAvailable("there is no Wi-Fi adapter".into()))?;
            (object_path(device)?, nm::no_object())
        } else {
            return Err(Error::NotFound(format!(
                "the network {name} is not in range"
            )));
        };
        add_and_connect(&self.shared.system, &profile, &device, &radio).await
    }
}

fn object_path(path: &str) -> Result<ObjectPath<'_>> {
    ObjectPath::try_from(path).map_err(|error| Error::Failed(error.to_string()))
}
