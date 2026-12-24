//! Small helpers for calls to the services below.

use std::time::Duration;

use nexus_core::{Dict, Error, Result};
use zbus::{DBusError, OwnedVariant, Variant, proxy};

/// A service that needs longer than this to answer a plain question hangs.
/// Actions that may ask for a password have no limit.
const ANSWER_LIMIT: Duration = Duration::from_secs(10);

/// zbus has a proxy for this interface too, but that one cannot allow a
/// password prompt.
#[proxy(interface = "org.freedesktop.DBus.Properties")]
pub trait Properties {
    fn get_all(&self, interface: &str) -> zbus::Result<Dict>;

    #[zbus(allow_interactive_auth)]
    fn set(&self, interface: &str, name: &str, value: &Variant<'_>) -> zbus::Result<()>;
}

/// Takes one property out of the reply of `GetAll`. `None` if it is missing or
/// has another type.
pub fn take<T: TryFrom<OwnedVariant>>(properties: &mut Dict, name: &str) -> Option<T> {
    properties
        .remove(name)
        .and_then(|value| value.try_into().ok())
}

/// Waits for an answer, but not forever.
pub async fn answer<T>(call: impl Future<Output = zbus::Result<T>>) -> Result<T> {
    match tokio::time::timeout(ANSWER_LIMIT, call).await {
        Ok(result) => result.map_err(service_error),
        Err(_) => Err(Error::NotAvailable("the service does not answer".into())),
    }
}

/// Like [`Error::from_service`], with the names that matter here. zbus reports
/// the standard errors as `Error::FDO`, which `from_service` calls `Failed`.
pub fn service_error(error: zbus::Error) -> Error {
    let (name, detail) = match &error {
        zbus::Error::MethodError(name, detail, _) => (name.to_string(), detail.clone()),
        zbus::Error::FDO(error) => (
            error.name().to_string(),
            error.description().map(str::to_owned),
        ),
        _ => return Error::from_service(error),
    };
    let text = detail.unwrap_or_else(|| name.clone());
    match name.as_str() {
        "org.freedesktop.DBus.Error.ServiceUnknown"
        | "org.freedesktop.DBus.Error.NameHasNoOwner"
        | "org.freedesktop.DBus.Error.NoReply"
        | "org.freedesktop.DBus.Error.Disconnected"
        | "org.freedesktop.DBus.Error.NotSupported"
        | "org.freedesktop.login1.SleepVerbNotSupported"
        | "org.freedesktop.login1.NotInControl" => Error::NotAvailable(text),
        "org.freedesktop.DBus.Error.AccessDenied"
        | "org.freedesktop.DBus.Error.AuthFailed"
        | "org.freedesktop.DBus.Error.InteractiveAuthorizationRequired" => {
            Error::NotAuthorized(text)
        }
        "org.freedesktop.DBus.Error.InvalidArgs" => Error::InvalidArgument(text),
        "org.freedesktop.DBus.Error.UnknownObject" => Error::NotFound(text),
        "org.freedesktop.login1.BlockedByInhibitorLock"
        | "org.freedesktop.login1.OperationInProgress" => Error::Busy(text),
        _ => Error::Failed(text),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn standard_errors_keep_their_meaning() {
        let error = |error: zbus::fdo::Error| service_error(error.into());
        assert_eq!(
            error(zbus::fdo::Error::AccessDenied("no".into())),
            Error::NotAuthorized("no".into())
        );
        assert_eq!(
            error(zbus::fdo::Error::ServiceUnknown("gone".into())),
            Error::NotAvailable("gone".into())
        );
        assert_eq!(
            error(zbus::fdo::Error::NoMemory("full".into())),
            Error::Failed("full".into())
        );
    }

    #[test]
    fn takes_only_the_right_type() {
        let mut properties = nexus_core::dict! { "Type" => 2u32, "Model" => "X" };
        assert_eq!(take::<u32>(&mut properties, "Type"), Some(2));
        assert_eq!(take::<u32>(&mut properties, "Type"), None);
        assert_eq!(take::<f64>(&mut properties, "Model"), None);
    }
}
