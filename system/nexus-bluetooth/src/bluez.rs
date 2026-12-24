//! The BlueZ interfaces that this service calls, and their errors.
//!
//! Every proxy is addressed to the unique name of the running daemon. A call
//! can then never start BlueZ again while it shuts down.

use nexus_core::Error;
use zbus::names::OwnedUniqueName;
use zbus::proxy::CacheProperties;
use zbus::{Connection, DBusError, ObjectPath, fdo, proxy};

pub const NAME: &str = "org.bluez";

#[proxy(interface = "org.bluez.Adapter1", default_service = "org.bluez")]
pub trait Adapter {
    fn start_discovery(&self) -> zbus::Result<()>;
    fn stop_discovery(&self) -> zbus::Result<()>;
    fn remove_device(&self, device: &ObjectPath<'_>) -> zbus::Result<()>;
    #[zbus(property)]
    fn set_powered(&self, value: bool) -> zbus::Result<()>;
    #[zbus(property)]
    fn set_discoverable(&self, value: bool) -> zbus::Result<()>;
}

#[proxy(interface = "org.bluez.Device1", default_service = "org.bluez")]
pub trait Device {
    fn pair(&self) -> zbus::Result<()>;
    fn cancel_pairing(&self) -> zbus::Result<()>;
    fn connect(&self) -> zbus::Result<()>;
    fn disconnect(&self) -> zbus::Result<()>;
    #[zbus(property)]
    fn set_trusted(&self, value: bool) -> zbus::Result<()>;
}

#[proxy(
    interface = "org.bluez.AgentManager1",
    default_service = "org.bluez",
    default_path = "/org/bluez"
)]
pub trait AgentManager {
    fn register_agent(&self, agent: &ObjectPath<'_>, capability: &str) -> zbus::Result<()>;
}

pub async fn adapter(
    system: &Connection,
    owner: &OwnedUniqueName,
    path: &str,
) -> zbus::Result<AdapterProxy<'static>> {
    AdapterProxy::builder(system)
        .destination(owner.clone())
        .path(path.to_owned())
        .cache_properties(CacheProperties::No)
        .build()
        .await
}

pub async fn device(
    system: &Connection,
    owner: &OwnedUniqueName,
    path: &str,
) -> zbus::Result<DeviceProxy<'static>> {
    DeviceProxy::builder(system)
        .destination(owner.clone())
        .path(path.to_owned())
        .cache_properties(CacheProperties::No)
        .build()
        .await
}

pub async fn agent_manager(
    system: &Connection,
    owner: &OwnedUniqueName,
) -> zbus::Result<AgentManagerProxy<'static>> {
    AgentManagerProxy::builder(system)
        .destination(owner.clone())
        .cache_properties(CacheProperties::No)
        .build()
        .await
}

/// The D-Bus name and the text of an error reply. zbus keeps standard errors
/// apart from those of other domains.
fn parts(error: &zbus::Error) -> Option<(String, String)> {
    match error {
        zbus::Error::MethodError(name, text, _) => {
            Some((name.to_string(), text.clone().unwrap_or_default()))
        }
        zbus::Error::FDO(error) => match error.as_ref() {
            fdo::Error::ZBus(inner) => parts(inner),
            standard => Some((
                standard.name().to_string(),
                standard.description().unwrap_or_default().to_owned(),
            )),
        },
        _ => None,
    }
}

/// Whether BlueZ replied `org.bluez.Error.<name>`.
pub fn is(error: &zbus::Error, name: &str) -> bool {
    parts(error).is_some_and(|(full, _)| full.strip_prefix("org.bluez.Error.") == Some(name))
}

/// Turns an error of BlueZ into one of the contract.
pub fn client_error(error: zbus::Error) -> Error {
    let Some((name, text)) = parts(&error) else {
        return Error::from_service(error);
    };
    translate(&name, &text).unwrap_or_else(|| Error::from_service(error))
}

fn translate(name: &str, text: &str) -> Option<Error> {
    let text = if text.is_empty() { name } else { text }.to_owned();
    if let Some(standard) = name.strip_prefix("org.freedesktop.DBus.Error.") {
        return Some(match standard {
            "ServiceUnknown" | "NameHasNoOwner" | "NoReply" | "Disconnected" => {
                Error::NotAvailable(text)
            }
            "AccessDenied" | "AuthFailed" | "InteractiveAuthorizationRequired" => {
                Error::NotAuthorized(text)
            }
            "InvalidArgs" => Error::InvalidArgument(text),
            // BlueZ removes the object of a device that it forgets, and with
            // the last object of a path its interfaces.
            "UnknownObject" | "UnknownMethod" | "UnknownInterface" => Error::NotFound(text),
            _ => Error::Failed(text),
        });
    }
    Some(match name.strip_prefix("org.bluez.Error.")? {
        // The kernel refused to power on. BlueZ 5.85 has this name only for
        // rfkill, soft and hard.
        "Blocked" => Error::Failed(
            "Bluetooth is blocked by airplane mode or a hardware switch (rfkill)".into(),
        ),
        "NotReady" => Error::NotAvailable("Bluetooth is turned off".into()),
        "NotAvailable" | "NoSuchAdapter" => Error::NotAvailable(text),
        "InProgress" | "Busy" => Error::Busy(text),
        "DoesNotExist" => Error::NotFound(text),
        "InvalidArguments" => Error::InvalidArgument(text),
        "NotAuthorized" | "NotPermitted" => Error::NotAuthorized(text),
        "AuthenticationCanceled" | "Canceled" => Error::Cancelled(text),
        _ => Error::Failed(text),
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn translates_bluez_errors() {
        let kind = |name: &str| translate(&format!("org.bluez.Error.{name}"), "text").unwrap();
        assert_eq!(kind("InProgress"), Error::Busy("text".into()));
        assert_eq!(kind("DoesNotExist"), Error::NotFound("text".into()));
        assert_eq!(
            kind("AuthenticationCanceled"),
            Error::Cancelled("text".into())
        );
        assert_eq!(
            kind("ConnectionAttemptFailed"),
            Error::Failed("text".into())
        );
        assert!(kind("Blocked").message().contains("rfkill"));
        assert!(matches!(kind("NotReady"), Error::NotAvailable(_)));
    }

    #[test]
    fn translates_standard_errors() {
        // zbus reports these as `Error::FDO`.
        let error = zbus::Error::FDO(Box::new(fdo::Error::NoReply("gone".into())));
        assert_eq!(client_error(error), Error::NotAvailable("gone".into()));
        let error = zbus::Error::FDO(Box::new(fdo::Error::UnknownObject("no".into())));
        assert_eq!(client_error(error), Error::NotFound("no".into()));
    }

    #[test]
    fn keeps_a_reason_when_bluez_gives_no_text() {
        let error = translate("org.bluez.Error.Failed", "").unwrap();
        assert_eq!(error, Error::Failed("org.bluez.Error.Failed".into()));
    }
}
