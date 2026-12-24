//! A small BlueZ for what python-dbusmock lacks: calls to the agent, the
//! battery and rfkill. It follows the source of BlueZ 5.85 in the parts that
//! matter here, such as what `CancelPairing` does without a pairing.

use std::sync::atomic::{AtomicBool, AtomicU32, Ordering};
use std::sync::{Arc, Mutex};

use nexus_core::testing::TestBuses;
use tokio::sync::Notify;
use zbus::message::Header;
use zbus::object_server::{InterfaceRef, SignalEmitter};
use zbus::{Connection, Message, ObjectPath, OwnedObjectPath, fdo, interface};

pub const ADAPTER: &str = "/org/bluez/hci0";
pub const DEVICE: &str = "/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF";

#[derive(Debug, zbus::DBusError)]
#[zbus(prefix = "org.bluez.Error")]
pub enum BluezError {
    #[zbus(error)]
    ZBus(zbus::Error),
    AlreadyExists(String),
    AuthenticationCanceled(String),
    AuthenticationFailed(String),
    Blocked(String),
    DoesNotExist(String),
    Failed(String),
}

type Result<T> = std::result::Result<T, BluezError>;

#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Ask {
    Confirm(u32),
    Passkey(u32),
    Pin,
    /// Shows a passkey. The pairing ends with `typed`.
    Show(u32),
}

#[derive(Default)]
pub struct State {
    /// The bus name and path of the registered agent.
    pub agent: Mutex<Option<(String, OwnedObjectPath)>>,
    pub registrations: AtomicU32,
    pub default_requests: AtomicU32,
    pub blocked: AtomicBool,
    /// What `Pair` asks.
    pub ask: Mutex<Option<Ask>>,
    /// The PIN that the agent gave.
    pub pin: Mutex<String>,
    pub typed: Notify,
    /// How often `Pair` was called.
    pub pairs: AtomicU32,
    /// `RegisterAgent` fails this many times.
    pub refusals: AtomicU32,
    /// `GetManagedObjects` failed this many times. See [`Bluez::start_broken`].
    pub broken: AtomicU32,
    /// The adapter accepts a new value of `Powered` but does not take it.
    pub stuck: AtomicBool,
    /// `Pair` replies only after `services`, as BlueZ does while it reads the
    /// services of a device that is paired already.
    pub slow: AtomicBool,
    pub services: Notify,
    /// The real address of the device, once it is known.
    address: Mutex<Option<String>>,
    cancel: Notify,
    bonding: AtomicBool,
}

struct Manager(Arc<State>);

#[interface(name = "org.bluez.AgentManager1")]
impl Manager {
    async fn register_agent(
        &self,
        agent: ObjectPath<'_>,
        capability: &str,
        #[zbus(header)] header: Header<'_>,
    ) -> Result<()> {
        assert_eq!(capability, "KeyboardDisplay");
        let refused = |left: u32| left.checked_sub(1);
        if self
            .0
            .refusals
            .fetch_update(Ordering::SeqCst, Ordering::SeqCst, refused)
            .is_ok()
        {
            return Err(BluezError::Failed("Not now".into()));
        }
        let mut slot = self.0.agent.lock().unwrap();
        if slot.is_some() {
            return Err(BluezError::AlreadyExists("Already Exists".into()));
        }
        *slot = Some((header.sender().unwrap().to_string(), agent.into()));
        self.0.registrations.fetch_add(1, Ordering::SeqCst);
        Ok(())
    }

    async fn request_default_agent(&self, _agent: ObjectPath<'_>) {
        self.0.default_requests.fetch_add(1, Ordering::SeqCst);
    }
}

struct Adapter {
    state: Arc<State>,
    powered: bool,
}

#[interface(name = "org.bluez.Adapter1")]
impl Adapter {
    #[zbus(property)]
    async fn powered(&self) -> bool {
        self.powered
    }

    #[zbus(property)]
    async fn set_powered(&mut self, value: bool) -> Result<()> {
        if value && self.state.blocked.load(Ordering::SeqCst) {
            return Err(BluezError::Blocked("Blocked through rfkill".into()));
        }
        if !self.state.stuck.load(Ordering::SeqCst) {
            self.powered = value;
        }
        Ok(())
    }

    #[zbus(property)]
    async fn discoverable(&self) -> bool {
        false
    }

    #[zbus(property)]
    async fn set_discoverable(&mut self, _value: bool) -> Result<()> {
        Err(BluezError::Failed("Not Powered".into()))
    }

    #[zbus(property)]
    async fn discovering(&self) -> bool {
        false
    }
}

pub struct Device {
    state: Arc<State>,
    paired: AtomicBool,
    trusted: AtomicBool,
    connected: AtomicBool,
}

#[interface(name = "org.bluez.Device1")]
impl Device {
    #[zbus(property)]
    async fn adapter(&self) -> OwnedObjectPath {
        ObjectPath::try_from(ADAPTER).unwrap().into()
    }

    #[zbus(property)]
    async fn address(&self) -> String {
        let real = self.state.address.lock().unwrap().clone();
        real.unwrap_or_else(|| super::PHONE.to_owned())
    }

    #[zbus(property)]
    async fn alias(&self) -> &str {
        "Keyboard"
    }

    #[zbus(property)]
    async fn paired(&self) -> bool {
        self.paired.load(Ordering::SeqCst)
    }

    #[zbus(property)]
    async fn connected(&self) -> bool {
        self.connected.load(Ordering::SeqCst)
    }

    #[zbus(property)]
    async fn trusted(&self) -> bool {
        self.trusted.load(Ordering::SeqCst)
    }

    #[zbus(property)]
    async fn set_trusted(&self, value: bool) {
        self.trusted.store(value, Ordering::SeqCst);
    }

    async fn pair(
        &self,
        #[zbus(connection)] connection: &Connection,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) -> Result<()> {
        self.state.pairs.fetch_add(1, Ordering::SeqCst);
        self.state.bonding.store(true, Ordering::SeqCst);
        let result = tokio::select! {
            result = self.bond(connection) => result,
            () = self.state.cancel.notified() => {
                call_agent(connection, &self.state, "Cancel", &()).await?;
                Err(BluezError::AuthenticationCanceled("Authentication Canceled".into()))
            }
        };
        self.state.bonding.store(false, Ordering::SeqCst);
        result?;
        self.paired.store(true, Ordering::SeqCst);
        self.paired_changed(&emitter).await?;
        if self.state.slow.load(Ordering::SeqCst) {
            self.state.services.notified().await;
        }
        Ok(())
    }

    async fn cancel_pairing(
        &self,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) -> Result<()> {
        if self.state.bonding.load(Ordering::SeqCst) {
            self.state.cancel.notify_one();
            return Ok(());
        }
        // This is what BlueZ does: it forgets the keys.
        self.paired.store(false, Ordering::SeqCst);
        self.paired_changed(&emitter).await?;
        Err(BluezError::DoesNotExist("Does Not Exist".into()))
    }

    async fn disconnect(&self, #[zbus(signal_emitter)] emitter: SignalEmitter<'_>) -> Result<()> {
        self.connected.store(false, Ordering::SeqCst);
        self.connected_changed(&emitter).await?;
        Ok(())
    }
}

impl Device {
    async fn bond(&self, connection: &Connection) -> Result<()> {
        let device = ObjectPath::try_from(DEVICE).unwrap();
        let ask = *self.state.ask.lock().unwrap();
        let failed = |_| BluezError::AuthenticationFailed("Authentication Failed".into());
        let state = &self.state;
        match ask {
            None => Ok(()),
            Some(Ask::Confirm(code)) => {
                call_agent(connection, state, "RequestConfirmation", &(device, code))
                    .await
                    .map(drop)
                    .map_err(failed)
            }
            Some(Ask::Passkey(code)) => {
                let reply = call_agent(connection, state, "RequestPasskey", &(device,))
                    .await
                    .map_err(failed)?;
                if reply.body().deserialize::<u32>().unwrap() == code {
                    Ok(())
                } else {
                    Err(failed(zbus::Error::InvalidReply))
                }
            }
            Some(Ask::Pin) => {
                let reply = call_agent(connection, state, "RequestPinCode", &(device,))
                    .await
                    .map_err(failed)?;
                *state.pin.lock().unwrap() = reply.body().deserialize().unwrap();
                Ok(())
            }
            Some(Ask::Show(code)) => {
                for entered in 0..3u16 {
                    let body = (&device, code, entered);
                    call_agent(connection, state, "DisplayPasskey", &body)
                        .await
                        .map_err(failed)?;
                }
                state.typed.notified().await;
                Ok(())
            }
        }
    }
}

/// An object manager that never works.
struct Broken(Arc<State>);

#[interface(name = "org.freedesktop.DBus.ObjectManager")]
impl Broken {
    async fn get_managed_objects(&self) -> Result<()> {
        self.0.broken.fetch_add(1, Ordering::SeqCst);
        Err(BluezError::Failed("Not now".into()))
    }
}

struct Battery;

#[interface(name = "org.bluez.Battery1")]
impl Battery {
    #[zbus(property)]
    async fn percentage(&self) -> u8 {
        73
    }
}

async fn call_agent<B: serde::Serialize + zbus::Type>(
    connection: &Connection,
    state: &State,
    method: &str,
    body: &B,
) -> zbus::Result<Message> {
    let (name, path) = state.agent.lock().unwrap().clone().expect("no agent");
    connection
        .call_method(
            Some(name.as_str()),
            &path,
            Some("org.bluez.Agent1"),
            method,
            body,
        )
        .await
}

pub struct Bluez {
    pub connection: Connection,
    pub state: Arc<State>,
}

impl Bluez {
    /// Starts with one adapter and one device.
    pub async fn start(buses: &TestBuses) -> Self {
        let bluez = Self::start_broken(buses).await;
        bluez.repair().await;
        bluez.take_name().await;
        bluez
    }

    pub async fn take_name(&self) {
        self.connection.request_name("org.bluez").await.unwrap();
    }

    /// Makes the list of objects work.
    pub async fn repair(&self) {
        let server = self.connection.object_server();
        server.remove::<Broken, _>("/").await.unwrap();
        server.at("/", fdo::ObjectManager).await.unwrap();
    }

    /// Without its name yet, and without a list of objects.
    pub async fn start_broken(buses: &TestBuses) -> Self {
        let connection = buses.system_client().await;
        let state = Arc::<State>::default();
        let server = connection.object_server();
        server.at("/", Broken(state.clone())).await.unwrap();
        server
            .at("/org/bluez", Manager(state.clone()))
            .await
            .unwrap();
        let adapter = Adapter {
            state: state.clone(),
            powered: true,
        };
        server.at(ADAPTER, adapter).await.unwrap();
        let device = Device {
            state: state.clone(),
            paired: AtomicBool::default(),
            trusted: AtomicBool::default(),
            connected: AtomicBool::default(),
        };
        server.at(DEVICE, device).await.unwrap();
        Self { connection, state }
    }

    pub fn asks(&self, ask: Ask) {
        *self.state.ask.lock().unwrap() = Some(ask);
    }

    pub async fn agent<B: serde::Serialize + zbus::Type>(
        &self,
        method: &str,
        body: &B,
    ) -> zbus::Result<Message> {
        call_agent(&self.connection, &self.state, method, body).await
    }

    pub fn registrations(&self) -> u32 {
        self.state.registrations.load(Ordering::SeqCst)
    }

    pub async fn add_battery(&self) {
        let server = self.connection.object_server();
        server.at(DEVICE, Battery).await.unwrap();
    }

    pub async fn remove_battery(&self) {
        let server = self.connection.object_server();
        server.remove::<Battery, _>(DEVICE).await.unwrap();
    }

    /// Changes the state of the device as the kernel would.
    pub async fn set_device(&self, paired: bool, connected: bool) {
        let server = self.connection.object_server();
        let reference: InterfaceRef<Device> = server.interface(DEVICE).await.unwrap();
        let device = reference.get().await;
        device.connected.store(connected, Ordering::SeqCst);
        device.paired.store(paired, Ordering::SeqCst);
        let emitter = reference.signal_emitter();
        device.connected_changed(emitter).await.unwrap();
        device.paired_changed(emitter).await.unwrap();
    }

    /// The device tells its real address, as devices with a private one do
    /// while they are being paired.
    pub async fn set_address(&self, address: &str) {
        *self.state.address.lock().unwrap() = Some(address.to_owned());
        let server = self.connection.object_server();
        let reference: InterfaceRef<Device> = server.interface(DEVICE).await.unwrap();
        let device = reference.get().await;
        device
            .address_changed(reference.signal_emitter())
            .await
            .unwrap();
    }

    /// Ends as a stopping daemon does: it releases the agent, then leaves.
    pub async fn stop(self) {
        self.agent("Release", &()).await.unwrap();
        self.connection.close().await.unwrap();
    }
}
