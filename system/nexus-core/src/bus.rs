//! Bus names and connections.

use zbus::Connection;

use crate::Result;

pub const SERVICE: &str = "io.github.davidgelmann.Nexus1";
pub const ROOT_PATH: &str = "/io/github/davidgelmann/Nexus1";
pub const RECOVERY_SERVICE: &str = "io.github.davidgelmann.NexusRecovery1";
pub const RECOVERY_PATH: &str = "/io/github/davidgelmann/NexusRecovery1";

/// The connections that the user services share.
#[derive(Clone, Debug)]
pub struct Context {
    /// Where NEXUS offers its interfaces.
    pub session: Connection,
    /// Where NetworkManager, BlueZ, UPower and the others are.
    pub system: Connection,
}

impl Context {
    pub async fn connect() -> Result<Self> {
        Ok(Self {
            session: Connection::session().await?,
            system: Connection::system().await?,
        })
    }
}
