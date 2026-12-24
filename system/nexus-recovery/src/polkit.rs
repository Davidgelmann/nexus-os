//! Asks polkit whether a caller may do something.

use std::collections::HashMap;

use nexus_core::{Error, Result};
use zbus::{Connection, Variant, proxy};

#[proxy(
    interface = "org.freedesktop.PolicyKit1.Authority",
    default_service = "org.freedesktop.PolicyKit1",
    default_path = "/org/freedesktop/PolicyKit1/Authority"
)]
trait Authority {
    fn check_authorization(
        &self,
        subject: &(&str, HashMap<&str, Variant<'_>>),
        action_id: &str,
        details: &HashMap<&str, &str>,
        flags: u32,
        cancellation_id: &str,
    ) -> zbus::Result<(bool, bool, HashMap<String, String>)>;
}

/// Lets polkit show a password dialog.
const ALLOW_USER_INTERACTION: u32 = 1;

/// The actions in `data/io.github.davidgelmann.NexusRecovery1.policy`.
#[derive(Clone, Copy, Debug)]
pub enum Action {
    Create,
    Delete,
    /// Also for cancelling a restore.
    Restore,
}

impl Action {
    pub fn id(self) -> &'static str {
        match self {
            Self::Create => "io.github.davidgelmann.NexusRecovery1.create",
            Self::Delete => "io.github.davidgelmann.NexusRecovery1.delete",
            Self::Restore => "io.github.davidgelmann.NexusRecovery1.restore",
        }
    }
}

/// Succeeds only when polkit says yes. `caller` is the unique bus name, which
/// the bus itself puts into a message and never gives to another program.
pub async fn check(connection: &Connection, caller: &str, action: Action) -> Result<()> {
    // Whatever goes wrong here, there is no permission.
    let failed = |error: zbus::Error| Error::NotAvailable(format!("polkit: {error}"));
    let authority = AuthorityProxy::new(connection).await.map_err(failed)?;
    let subject = (
        "system-bus-name",
        HashMap::from([("name", Variant::from(caller))]),
    );
    let (authorized, _, details) = authority
        .check_authorization(
            &subject,
            action.id(),
            &HashMap::new(),
            ALLOW_USER_INTERACTION,
            "",
        )
        .await
        .map_err(failed)?;
    if authorized {
        return Ok(());
    }
    if details.contains_key("polkit.dismissed") {
        return Err(Error::Cancelled("the password dialog was closed".into()));
    }
    Err(Error::NotAuthorized(format!(
        "polkit did not allow {}",
        action.id()
    )))
}
