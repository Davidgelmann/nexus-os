//! Waits until a connection is up, and explains why it is not.

use std::future::Future;
use std::time::Duration;

use futures_util::StreamExt;
use nexus_core::{Error, Result};
use tokio::time::Instant;
use zbus::{Connection, MatchRule, Message, MessageStream, message};

use crate::model::{ACTIVATED, object_paths};
use crate::nm;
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
