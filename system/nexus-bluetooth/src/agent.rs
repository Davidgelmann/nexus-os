//! The pairing agent that BlueZ calls.
//!
//! BlueZ picks the agent like this (`src/agent.c`, `src/device.c` in 5.85):
//! pairing that a connection starts with `Pair` uses the agent of that
//! connection. All other pairing, and service requests, use the default agent.
//! The first agent becomes the default. Later ones wait in a queue and take
//! over when the default agent leaves.
//!
//! So this service registers its agent and never calls `RequestDefaultAgent`.
//! KDE's Bluedevil does call it, and in a Plasma session incoming requests
//! stay with it, while pairing from NEXUS stays here. Without Bluedevil this
//! agent is the only one, therefore the default.

use std::sync::Arc;

use zbus::message::Header;
use zbus::names::OwnedUniqueName;
use zbus::{ObjectPath, interface};

use crate::Shared;
use crate::address::Peer;
use crate::bluez;
use crate::prompts::{Answer, Kind};

pub const PATH: &str = "/io/github/davidgelmann/Nexus1/BluetoothAgent";

/// The errors that BlueZ knows from agents.
#[derive(Debug, PartialEq, zbus::DBusError)]
#[zbus(prefix = "org.bluez.Error")]
pub enum AgentError {
    #[zbus(error)]
    ZBus(zbus::Error),
    Rejected(String),
    Canceled(String),
}

type Result<T> = std::result::Result<T, AgentError>;

pub struct Agent {
    shared: Arc<Shared>,
}

/// Registers the agent with the running daemon.
pub async fn register(shared: &Shared, owner: &OwnedUniqueName) -> zbus::Result<()> {
    let manager = bluez::agent_manager(&shared.system, owner).await?;
    // With both a keyboard and a display, BlueZ can use every way of pairing.
    match manager
        .register_agent(&ObjectPath::try_from(PATH)?, "KeyboardDisplay")
        .await
    {
        Err(error) if bluez::is(&error, "AlreadyExists") => Ok(()),
        result => result,
    }
}

impl Agent {
    pub fn new(shared: Arc<Shared>) -> Self {
        Self { shared }
    }

    /// Only the running BlueZ may ask the person something. The number is for
    /// putting calls in order.
    fn check(&self, header: &Header<'_>) -> Result<u32> {
        let model = self.shared.model.borrow();
        let owner = model.owner.as_ref().map(|name| name.as_str());
        if owner.is_none() || header.sender().map(|name| name.as_str()) != owner {
            return Err(AgentError::Rejected("only BlueZ may call the agent".into()));
        }
        Ok(header.primary().serial_num().get())
    }

    fn peer(&self, device: &ObjectPath<'_>) -> Result<Peer> {
        self.shared
            .model
            .borrow()
            .peer(device.as_str())
            .ok_or_else(|| AgentError::Rejected("this is not a device".into()))
    }

    async fn ask(
        &self,
        header: &Header<'_>,
        device: &ObjectPath<'_>,
        kind: Kind,
        code: String,
    ) -> Result<String> {
        let serial = self.check(header)?;
        let peer = self.peer(device)?;
        match self.shared.prompts.ask(&peer, kind, code, serial).await {
            Answer::Accepted(code) => Ok(code),
            Answer::Refused => {
                self.shared.pairings.decline(&peer.path);
                Err(AgentError::Rejected("the person refused".into()))
            }
            Answer::Cancelled => Err(AgentError::Canceled("nobody answered".into())),
        }
    }

    fn show(&self, header: &Header<'_>, device: &ObjectPath<'_>, code: String) -> Result<()> {
        self.check(header)?;
        let peer = self.peer(device)?;
        let model = self.shared.model.borrow();
        self.shared
            .prompts
            .show(&peer, code, model.device_at(device.as_str()));
        Ok(())
    }
}

#[interface(name = "org.bluez.Agent1", introspection_docs = false)]
impl Agent {
    /// BlueZ dropped the agent, usually because it is stopping.
    async fn release(&self, #[zbus(header)] header: Header<'_>) -> Result<()> {
        self.check(&header)?;
        self.shared.prompts.end_all();
        self.shared.released.notify_one();
        Ok(())
    }

    async fn cancel(&self, #[zbus(header)] header: Header<'_>) -> Result<()> {
        let serial = self.check(&header)?;
        self.shared.prompts.cancel(serial);
        Ok(())
    }

    async fn request_pin_code(
        &self,
        device: ObjectPath<'_>,
        #[zbus(header)] header: Header<'_>,
    ) -> Result<String> {
        self.ask(&header, &device, Kind::EnterPin, String::new())
            .await
    }

    async fn request_passkey(
        &self,
        device: ObjectPath<'_>,
        #[zbus(header)] header: Header<'_>,
    ) -> Result<u32> {
        let code = self
            .ask(&header, &device, Kind::EnterPasskey, String::new())
            .await?;
        code.parse()
            .map_err(|_| AgentError::Rejected("the passkey is not a number".into()))
    }

    /// BlueZ wants the reply at once. It ends the display through the result
    /// of the pairing.
    async fn display_pin_code(
        &self,
        device: ObjectPath<'_>,
        pincode: String,
        #[zbus(header)] header: Header<'_>,
    ) -> Result<()> {
        self.show(&header, &device, pincode)
    }

    async fn display_passkey(
        &self,
        device: ObjectPath<'_>,
        passkey: u32,
        _entered: u16,
        #[zbus(header)] header: Header<'_>,
    ) -> Result<()> {
        self.show(&header, &device, format!("{passkey:06}"))
    }

    async fn request_confirmation(
        &self,
        device: ObjectPath<'_>,
        passkey: u32,
        #[zbus(header)] header: Header<'_>,
    ) -> Result<()> {
        self.ask(&header, &device, Kind::Confirm, format!("{passkey:06}"))
            .await
            .map(drop)
    }

    /// Another device wants to pair and has no way to compare codes.
    async fn request_authorization(
        &self,
        device: ObjectPath<'_>,
        #[zbus(header)] header: Header<'_>,
    ) -> Result<()> {
        self.ask(&header, &device, Kind::Authorize, String::new())
            .await
            .map(drop)
    }

    /// A device that is not trusted wants to use a service, such as audio.
    async fn authorize_service(
        &self,
        device: ObjectPath<'_>,
        _uuid: String,
        #[zbus(header)] header: Header<'_>,
    ) -> Result<()> {
        self.check(&header)?;
        let peer = self.peer(&device)?;
        // Devices connect their services right after pairing. While the person
        // pairs this device, the outcome is the answer: it becomes trusted.
        if let Some(paired) = self.shared.pairings.outcome(&peer.path).await {
            return if paired {
                Ok(())
            } else {
                Err(AgentError::Rejected("the pairing failed".into()))
            };
        }
        // The request can cross with the change to trusted.
        let trusted = self
            .shared
            .model
            .borrow()
            .device_at(device.as_str())
            .is_some_and(|device| device.paired && device.trusted);
        if trusted {
            return Ok(());
        }
        self.ask(&header, &device, Kind::Authorize, String::new())
            .await
            .map(drop)
    }
}
