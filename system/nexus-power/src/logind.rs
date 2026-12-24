//! Suspend, hibernate, reboot and power off, and writing the brightness. All
//! of it goes through logind, which decides what the session may do.

use nexus_core::{Error, Result};
use zbus::{Connection, proxy};

use crate::bus::{answer, service_error};
use crate::state::{Shared, Snapshot};
use crate::watch::Source;

/// `interactive` is the old way to allow a password prompt and the message
/// flag the new one. logind accepts either.
#[proxy(
    interface = "org.freedesktop.login1.Manager",
    default_service = "org.freedesktop.login1",
    default_path = "/org/freedesktop/login1"
)]
trait Manager {
    fn can_suspend(&self) -> zbus::Result<String>;
    fn can_hibernate(&self) -> zbus::Result<String>;
    fn can_reboot(&self) -> zbus::Result<String>;
    fn can_power_off(&self) -> zbus::Result<String>;

    #[zbus(allow_interactive_auth)]
    fn suspend(&self, interactive: bool) -> zbus::Result<()>;
    #[zbus(allow_interactive_auth)]
    fn hibernate(&self, interactive: bool) -> zbus::Result<()>;
    #[zbus(allow_interactive_auth)]
    fn reboot(&self, interactive: bool) -> zbus::Result<()>;
    #[zbus(allow_interactive_auth)]
    fn power_off(&self, interactive: bool) -> zbus::Result<()>;
}

/// `auto` is the session of the caller. For a user service, which is in no
/// session, logind takes the graphical session of its user.
#[proxy(
    interface = "org.freedesktop.login1.Session",
    default_service = "org.freedesktop.login1",
    default_path = "/org/freedesktop/login1/session/auto"
)]
trait Session {
    fn set_brightness(&self, subsystem: &str, name: &str, brightness: u32) -> zbus::Result<()>;
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Action {
    Suspend,
    Hibernate,
    Reboot,
    PowerOff,
}

impl Action {
    const ALL: [Self; 4] = [Self::Suspend, Self::Hibernate, Self::Reboot, Self::PowerOff];

    pub fn name(self) -> &'static str {
        match self {
            Self::Suspend => "suspend",
            Self::Hibernate => "hibernate",
            Self::Reboot => "reboot",
            Self::PowerOff => "power-off",
        }
    }

    fn from_name(name: &str) -> Result<Self> {
        Self::ALL
            .into_iter()
            .find(|action| action.name() == name)
            .ok_or_else(|| {
                Error::InvalidArgument(
                    "the action must be suspend, hibernate, reboot or power-off".into(),
                )
            })
    }
}

/// `yes` runs at once and `challenge` asks for a password. The other answers
/// (`no`, `na` and those about inhibitors) mean that a call would fail.
fn is_allowed(answer: &str) -> bool {
    matches!(answer, "yes" | "challenge")
}

#[derive(Debug)]
pub struct Logind;

impl Source for Logind {
    const NAME: &'static str = "org.freedesktop.login1";
    // Its signals tell of sessions, inhibitors and sleep, all of which can
    // change the answers. logind has no signal for the answers themselves.
    const PATH: &'static str = "/org/freedesktop/login1";
    type Data = Vec<Action>;

    async fn load(system: &Connection) -> Result<Vec<Action>> {
        answer(async {
            let manager = ManagerProxy::new(system).await?;
            let mut allowed = Vec::new();
            for action in Action::ALL {
                let reply = match action {
                    Action::Suspend => manager.can_suspend().await,
                    Action::Hibernate => manager.can_hibernate().await,
                    Action::Reboot => manager.can_reboot().await,
                    Action::PowerOff => manager.can_power_off().await,
                };
                if is_allowed(&reply?) {
                    allowed.push(action);
                }
            }
            Ok(allowed)
        })
        .await
    }

    fn apply(snapshot: &mut Snapshot, data: Option<Vec<Action>>) {
        snapshot.actions = data.unwrap_or_default();
    }
}

/// Runs an action if logind allows it at this moment.
pub async fn perform(system: &Connection, shared: &Shared, name: &str) -> Result<()> {
    let action = Action::from_name(name)?;
    // Not every reason for another answer has a signal, so ask again.
    let allowed = Logind::load(system).await?;
    let is_allowed = allowed.contains(&action);
    shared.update(|snapshot| snapshot.actions = allowed).await;
    if !is_allowed {
        return Err(Error::NotAvailable(format!(
            "{name} is not possible or not allowed now"
        )));
    }
    tracing::info!(action = name, "asking logind for a power action");
    let manager = ManagerProxy::new(system).await.map_err(service_error)?;
    match action {
        Action::Suspend => manager.suspend(true).await,
        Action::Hibernate => manager.hibernate(true).await,
        Action::Reboot => manager.reboot(true).await,
        Action::PowerOff => manager.power_off(true).await,
    }
    .map_err(service_error)
}

/// Writes a raw level. logind replies when the kernel has it.
pub async fn set_backlight(system: &Connection, name: &str, level: u32) -> Result<()> {
    answer(async {
        SessionProxy::new(system)
            .await?
            .set_brightness("backlight", name, level)
            .await
    })
    .await
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn only_yes_and_challenge_are_allowed() {
        assert!(is_allowed("yes") && is_allowed("challenge"));
        for answer in [
            "no",
            "na",
            "",
            "Yes",
            "inhibited",
            "inhibitor-blocked",
            "challenge-inhibitor-blocked",
        ] {
            assert!(!is_allowed(answer), "{answer}");
        }
    }

    #[test]
    fn names_are_exact() {
        for action in Action::ALL {
            assert_eq!(Action::from_name(action.name()), Ok(action));
        }
        for name in ["", "Suspend", "poweroff", "halt"] {
            assert!(matches!(
                Action::from_name(name),
                Err(Error::InvalidArgument(_))
            ));
        }
    }
}
