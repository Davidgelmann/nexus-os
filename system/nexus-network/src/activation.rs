//! Waits until a connection is up, and explains why it is not.

use std::collections::HashMap;
use std::future::Future;
use std::time::Duration;

use futures_util::StreamExt;
use nexus_core::{Error, Result};
use tokio::time::Instant;
use zbus::{Connection, MatchRule, Message, MessageStream, ObjectPath, Variant, message};

use crate::model::{ACTIVATED, object_paths};
use crate::nm::{self, Settings};
use crate::watcher::{new_owner, owner_changes};

/// NetworkManager has shorter limits for each step. This one only ends a wait
/// that would never end.
const LIMIT: Duration = Duration::from_secs(180);
/// The reason of the device can follow the end of the connection.
const REASON_WAIT: Duration = Duration::from_millis(500);

const DEACTIVATED: u32 = 4;
const DEVICE_FAILED: u32 = 120;
const DEVICE_DEACTIVATING: u32 = 110;
const DEVICE_DISCONNECTED: u32 = 30;
/// The first and the last state of a device that is connecting or connected.
const DEVICE_PREPARE: u32 = 40;
const DEVICE_ACTIVATED: u32 = 100;

/// Something that happened to a connection or a device.
#[derive(Clone, Debug, PartialEq)]
enum Event {
    Connection {
        path: String,
        state: u32,
        reason: u32,
    },
    Device {
        path: String,
        state: u32,
        reason: u32,
    },
    Gone,
}

impl Event {
    fn from_message(message: &Message) -> Option<Self> {
        let header = message.header();
        let path = header.path()?.to_string();
        let body = message.body();
        match header.interface()?.as_str() {
            nm::ACTIVE => {
                let (state, reason) = body.deserialize().ok()?;
                Some(Self::Connection {
                    path,
                    state,
                    reason,
                })
            }
            nm::DEVICE => {
                let (state, _, reason): (u32, u32, u32) = body.deserialize().ok()?;
                Some(Self::Device {
                    path,
                    state,
                    reason,
                })
            }
            _ => None,
        }
    }
}

/// How an attempt ended.
#[derive(Clone, Copy, Debug, PartialEq)]
enum End {
    Up,
    Down { connection: u32, device: u32 },
    Gone,
}

/// Finds the end of one connection among the events.
#[derive(Debug, Default)]
struct Tracker {
    active: String,
    devices: Vec<String>,
    device_reason: u32,
    /// The connection is down, for this reason.
    down: Option<u32>,
}

impl Tracker {
    fn feed(&mut self, event: &Event) {
        match event {
            Event::Connection {
                path,
                state: DEACTIVATED,
                reason,
            } if *path == self.active => self.down = Some(*reason),
            Event::Device {
                path,
                state: DEVICE_FAILED | DEVICE_DEACTIVATING | DEVICE_DISCONNECTED,
                reason,
            } if self.devices.contains(path) && self.device_reason == 0 => {
                self.device_reason = *reason;
            }
            // The device first left another network, and only now begins with
            // this connection.
            Event::Device {
                path,
                state: DEVICE_PREPARE..=DEVICE_ACTIVATED,
                ..
            } if self.devices.contains(path) => self.device_reason = 0,
            _ => {}
        }
    }

    fn end(&self) -> End {
        End::Down {
            connection: self.down.unwrap_or_default(),
            device: self.device_reason,
        }
    }
}

/// Listens to the states of connections and devices. Create it before the call
/// that starts a connection, because a failure can arrive before the reply.
pub struct Activation {
    system: Connection,
    states: MessageStream,
    owners: MessageStream,
    seen: Vec<Event>,
}

impl Activation {
    pub async fn new(system: &Connection) -> zbus::Result<Self> {
        let rule = MatchRule::builder()
            .msg_type(message::Type::Signal)
            .sender(nm::SERVICE)
            .path_namespace(nm::MANAGER_PATH)
            .member("StateChanged")
            .build()?;
        Ok(Self {
            system: system.clone(),
            states: MessageStream::for_match_rule(rule, system, None).await?,
            owners: owner_changes(system).await?,
            seen: Vec::new(),
        })
    }

    async fn next(&mut self) -> Event {
        loop {
            tokio::select! {
                message = self.states.next() => match message {
                    Some(Ok(message)) => if let Some(event) = Event::from_message(&message) {
                        return event;
                    },
                    Some(Err(_)) => {}
                    None => return Event::Gone,
                },
                message = self.owners.next() => match message {
                    // A new owner without the end of the old one cannot be.
                    Some(Ok(message)) if new_owner(&message).is_some() => {}
                    Some(Err(_)) => {}
                    Some(Ok(_)) | None => return Event::Gone,
                },
            }
        }
    }

    /// Runs a call while it keeps listening. The call can wait for a password
    /// dialog, and zbus stalls when nobody empties the queues.
    pub async fn during<T>(&mut self, call: impl Future<Output = T>) -> T {
        tokio::pin!(call);
        loop {
            tokio::select! {
                result = &mut call => return result,
                event = self.next() => {
                    let gone = event == Event::Gone;
                    self.seen.push(event);
                    if gone {
                        // The bus answers the call with an error now.
                        return call.await;
                    }
                }
            }
        }
    }

    /// Waits until the connection at this path is up.
    pub async fn wait(mut self, active: &str) -> Result<()> {
        let end = match tokio::time::timeout(LIMIT, self.follow(active)).await {
            Ok(end) => end,
            Err(_) => return Err(Error::Failed("connecting took too long".into())),
        };
        tracing::debug!(?end, "connection attempt ended");
        match end {
            End::Up => Ok(()),
            End::Gone => Err(Error::NotAvailable("NetworkManager stopped".into())),
            End::Down { connection, device } => Err(explain(connection, device)),
        }
    }

    async fn follow(&mut self, active: &str) -> End {
        let system = self.system.clone();
        let object = self
            .during(async {
                nm::properties(&system, active)
                    .await?
                    .get_all(nm::ACTIVE)
                    .await
            })
            .await;
        let mut tracker = Tracker {
            active: active.to_owned(),
            ..Tracker::default()
        };
        match object {
            Ok(object) => {
                if let Some(devices) = object.get("Devices") {
                    tracker.devices = object_paths(devices).into_iter().map(Into::into).collect();
                }
                match object.get("State").and_then(|state| state.try_into().ok()) {
                    Some(ACTIVATED) => return End::Up,
                    Some(DEACTIVATED) => tracker.down = Some(0),
                    _ => {}
                }
            }
            // It failed so fast that the object is gone already. Which device
            // it used is unknown then, so take what any of them said.
            Err(_) => {
                tracker.down = Some(0);
                tracker.devices = self
                    .seen
                    .iter()
                    .filter_map(|event| match event {
                        Event::Device { path, .. } => Some(path.clone()),
                        _ => None,
                    })
                    .collect();
            }
        }
        for event in std::mem::take(&mut self.seen) {
            if event == Event::Gone {
                return End::Gone;
            }
            tracker.feed(&event);
        }
        while tracker.down.is_none() {
            match self.next().await {
                Event::Gone => return End::Gone,
                Event::Connection {
                    path,
                    state: ACTIVATED,
                    ..
                } if path == active => return End::Up,
                event => tracker.feed(&event),
            }
        }
        let limit = Instant::now() + REASON_WAIT;
        while tracker.device_reason == 0 {
            match tokio::time::timeout_at(limit, self.next()).await {
                Ok(Event::Gone) | Err(_) => break,
                Ok(event) => tracker.feed(&event),
            }
        }
        tracker.end()
    }
}

/// Connects with a new profile, and saves the profile only once that worked.
///
/// Until then the profile is volatile: NetworkManager deletes it by itself when
/// the connection ends, even if this service is gone by then. That also needs no
/// permission, unlike deleting a saved profile.
pub async fn add_and_connect(
    system: &Connection,
    profile: &Settings,
    device: &ObjectPath<'_>,
    radio: &ObjectPath<'_>,
) -> Result<()> {
    let manager = nm::manager(system).await.map_err(nm::error)?;
    let options = HashMap::from([("persist", Variant::from("volatile"))]);
    let mut activation = Activation::new(system).await.map_err(nm::error)?;
    let (added, active, _) = activation
        .during(manager.add_and_activate_connection(profile, device, radio, options))
        .await
        .map_err(nm::error)?;
    activation.wait(&active).await?;
    let save = async {
        nm::profile(system, &added)
            .await?
            // Without settings, NetworkManager keeps those that it has.
            .update2(&Settings::new(), nm::TO_DISK, HashMap::new())
            .await
    };
    if let Err(error) = save.await {
        // The connection is up, which is what the caller asked for. Clients see
        // that it is not saved.
        tracing::warn!(%error, "cannot save the new connection");
    }
    Ok(())
}

/// Turns the reasons of NetworkManager into an error. The device knows more
/// than the connection, whose reason is often just "the device disconnected".
fn explain(connection: u32, device: u32) -> Error {
    // NMActiveConnectionStateReason.
    match connection {
        2 => return Error::Cancelled("the connection was stopped".into()),
        9 | 10 => return wrong_password(),
        11 => return Error::Cancelled("the profile was deleted".into()),
        _ => {}
    }
    // NMDeviceStateReason.
    match device {
        7 => wrong_password(),
        8..=11 => Error::Failed(
            "the network did not accept the connection; the password may be wrong or the signal too weak"
                .into(),
        ),
        5 | 6 | 15..=17 => Error::Failed("the network gave no address".into()),
        35 => Error::NotAvailable("the firmware of the network device is missing".into()),
        36 => Error::NotAvailable("the network device was removed".into()),
        37 => Error::Cancelled("networking was turned off".into()),
        38 => Error::Cancelled("the profile was deleted".into()),
        39 => Error::Cancelled("the connection was stopped".into()),
        40 => Error::Failed("the cable is not connected".into()),
        53 => Error::NotFound("the network is not in range".into()),
        60 => Error::Cancelled("another connection was started".into()),
        _ => match connection {
            6 | 7 => Error::Failed("connecting took too long".into()),
            _ => Error::Failed(format!(
                "the connection failed (NetworkManager reasons {connection} and {device})"
            )),
        },
    }
}

fn wrong_password() -> Error {
    Error::InvalidArgument("the password is wrong or missing".into())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn device(path: &str, state: u32, reason: u32) -> Event {
        Event::Device {
            path: path.into(),
            state,
            reason,
        }
    }

    #[test]
    fn keeps_the_first_reason_of_its_own_device() {
        let mut tracker = Tracker {
            active: "/active/1".into(),
            devices: vec!["/device/1".into()],
            ..Tracker::default()
        };
        // The end of the network that was used before.
        tracker.feed(&device("/device/1", DEVICE_DEACTIVATING, 60));
        tracker.feed(&device("/device/1", DEVICE_PREPARE, 0));
        // Wants a password, which is not the end yet.
        tracker.feed(&device("/device/1", 60, 8));
        tracker.feed(&device("/device/2", DEVICE_FAILED, 5));
        tracker.feed(&device("/device/1", DEVICE_FAILED, 7));
        tracker.feed(&device("/device/1", DEVICE_DISCONNECTED, 0));
        for (path, reason) in [("/active/2", 2), ("/active/1", 3)] {
            tracker.feed(&Event::Connection {
                path: path.into(),
                state: DEACTIVATED,
                reason,
            });
        }
        assert_eq!(
            tracker.end(),
            End::Down {
                connection: 3,
                device: 7
            }
        );
    }

    /// Volatile profiles and saving them later, with cables instead of Wi-Fi.
    #[tokio::test]
    #[ignore = "needs root and namespaces, see the README"]
    async fn the_real_networkmanager_saves_only_what_works() {
        use nexus_core::dict;
        use nexus_core::testing::{TestBuses, eventually};

        let buses = TestBuses::start();
        let mut real = crate::real::RealNetworkManager::start(&buses).await;
        real.run(&[
            "ip", "link", "add", "nexus0", "type", "veth", "peer", "name", "nexus1",
        ]);
        real.run(&["ip", "link", "set", "nexus1", "up"]);
        let system = buses.system_client().await;
        let find_device = async || {
            let path: zbus::Result<zbus::OwnedObjectPath> = async {
                system
                    .call_method(
                        Some(nm::SERVICE),
                        nm::MANAGER_PATH,
                        Some(nm::MANAGER),
                        "GetDeviceByIpIface",
                        &("nexus0",),
                    )
                    .await?
                    .body()
                    .deserialize()
            }
            .await;
            let path = path.ok()?;
            let properties = nm::properties(&system, &path).await.ok()?;
            let state = properties.get(nm::DEVICE, "State").await.ok()?;
            (u32::try_from(state) == Ok(DEVICE_DISCONNECTED)).then_some(path)
        };
        let profile = |name: &str, ip4| {
            Settings::from([
                (
                    "connection".to_owned(),
                    dict! { "id" => name, "type" => "802-3-ethernet", "autoconnect" => false },
                ),
                ("ipv4".to_owned(), ip4),
                ("ipv6".to_owned(), dict! { "method" => "disabled" }),
            ])
        };
        // Nothing answers DHCP, so this one fails after the given time.
        let failing = |seconds: i32| {
            let ip4 = dict! { "method" => "auto", "dhcp-timeout" => seconds, "may-fail" => false };
            profile("Failing", ip4)
        };
        let none = nm::no_object();

        eventually("the device is ready", async || {
            find_device().await.is_some()
        })
        .await;
        let device = find_device().await.unwrap();
        let result = add_and_connect(&system, &failing(1), &device, &none).await;
        assert!(matches!(result, Err(Error::Failed(_))), "{result:?}");
        eventually("the failed profile is gone", async || {
            profiles(&system).await.is_empty()
        })
        .await;
        assert!(real_files(&real).is_empty(), "{:?}", real_files(&real));

        // NetworkManager is killed in the middle of an attempt.
        eventually("the device is ready", async || {
            find_device().await.is_some()
        })
        .await;
        let device = find_device().await.unwrap();
        let settings = failing(600);
        let attempt = add_and_connect(&system, &settings, &device, &none);
        let (result, ()) = tokio::join!(attempt, async {
            eventually("the attempt runs", async || {
                profiles(&system).await.len() == 1
            })
            .await;
            assert!(real_files(&real).is_empty(), "{:?}", real_files(&real));
            real.stop_daemon();
        });
        assert!(matches!(result, Err(Error::NotAvailable(_))), "{result:?}");
        real.start_daemon(&buses).await;
        eventually("the device is ready", async || {
            find_device().await.is_some()
        })
        .await;
        eventually("the unfinished profile is gone", async || {
            profiles(&system).await.is_empty()
        })
        .await;

        let address = dict! { "address" => "198.51.100.10", "prefix" => 24u32 };
        let working = profile(
            "Working",
            dict! { "method" => "manual", "address-data" => vec![address] },
        );
        let device = find_device().await.unwrap();
        add_and_connect(&system, &working, &device, &none)
            .await
            .unwrap();
        let saved = profiles(&system).await;
        assert_eq!(saved.len(), 1);
        let flags = nm::properties(&system, &saved[0])
            .await
            .unwrap()
            .get(nm::PROFILE, "Flags")
            .await
            .unwrap();
        assert_eq!(u32::try_from(flags), Ok(0));
        assert_eq!(real_files(&real).len(), 1);

        // The same step does not lose the password of a Wi-Fi network.
        let wifi = crate::wifi::new_profile(
            "Home",
            b"Home",
            crate::wifi::Security::Wpa,
            "correct horse",
            false,
        );
        let in_memory = 0x2u32;
        let (wifi, _): (zbus::OwnedObjectPath, nexus_core::Dict) = system
            .call_method(
                Some(nm::SERVICE),
                "/org/freedesktop/NetworkManager/Settings",
                Some("org.freedesktop.NetworkManager.Settings"),
                "AddConnection2",
                &(&wifi, in_memory, nexus_core::Dict::new()),
            )
            .await
            .unwrap()
            .body()
            .deserialize()
            .unwrap();
        assert_eq!(real_files(&real).len(), 1);
        let wifi = nm::profile(&system, &wifi).await.unwrap();
        wifi.update2(&Settings::new(), nm::TO_DISK, HashMap::new())
            .await
            .unwrap();
        assert_eq!(real_files(&real).len(), 2);

        // Both are still there without a connection.
        real.stop_daemon();
        real.start_daemon(&buses).await;
        eventually("the saved profiles are back", async || {
            profiles(&system).await.len() == 2
        })
        .await;
        let mut passwords = Vec::new();
        for path in profiles(&system).await {
            let section = "802-11-wireless-security";
            let reply = system
                .call_method(
                    Some(nm::SERVICE),
                    path.as_str(),
                    Some(nm::PROFILE),
                    "GetSecrets",
                    &(section,),
                )
                .await;
            // The one for the cable has no such section.
            if let Ok(reply) = reply {
                let mut secrets: Settings = reply.body().deserialize().unwrap();
                passwords.extend(secrets.get_mut(section).and_then(|keys| keys.remove("psk")));
            }
        }
        assert_eq!(passwords, [nexus_core::dict::value("correct horse")]);
    }

    /// The profiles on the disk of the real NetworkManager. Ubuntu's version
    /// keeps them as files of netplan.
    fn real_files(real: &crate::real::RealNetworkManager) -> Vec<String> {
        ["etc/NetworkManager/system-connections", "etc/netplan"]
            .into_iter()
            .filter_map(|folder| std::fs::read_dir(real.root(folder)).ok())
            .flatten()
            .map(|file| file.unwrap().file_name().into_string().unwrap())
            .collect()
    }

    /// All profiles but the one of the loopback device.
    async fn profiles(system: &Connection) -> Vec<String> {
        let list: Vec<zbus::OwnedObjectPath> = system
            .call_method(
                Some(nm::SERVICE),
                "/org/freedesktop/NetworkManager/Settings",
                Some("org.freedesktop.NetworkManager.Settings"),
                "ListConnections",
                &(),
            )
            .await
            .unwrap()
            .body()
            .deserialize()
            .unwrap();
        let mut found = Vec::new();
        for path in list {
            let Ok(profile) = nm::profile(system, &path).await else {
                continue;
            };
            let Ok(settings) = profile.get_settings().await else {
                continue;
            };
            if settings["connection"]["type"] != nexus_core::dict::value("loopback") {
                found.push(path.to_string());
            }
        }
        found
    }

    #[test]
    fn explains_failures() {
        assert!(matches!(explain(3, 7), Error::InvalidArgument(_)));
        assert!(matches!(explain(9, 0), Error::InvalidArgument(_)));
        assert!(matches!(explain(2, 0), Error::Cancelled(_)));
        assert!(matches!(explain(3, 60), Error::Cancelled(_)));
        assert!(matches!(explain(3, 53), Error::NotFound(_)));
        assert!(matches!(explain(3, 5), Error::Failed(_)));
        assert!(matches!(explain(1, 1), Error::Failed(_)));
    }
}
