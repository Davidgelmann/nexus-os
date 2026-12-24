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

/// Like [`Error::from_service`], with the names that logind adds.
pub fn service_error(error: zbus::Error) -> Error {
    let (name, text) = match &error {
        zbus::Error::MethodError(name, detail, _) => {
            let text = detail.clone().unwrap_or_else(|| name.to_string());
            (name.to_string(), text)
        }
        // zbus has its own variant for the standard names.
        zbus::Error::FDO(standard) => (
            standard.name().to_string(),
            standard.description().unwrap_or_default().to_owned(),
        ),
        _ => return Error::from_service(error),
    };
    match name.as_str() {
        // The kernel or the firmware cannot do it.
        "org.freedesktop.DBus.Error.NotSupported"
        | "org.freedesktop.login1.SleepVerbNotSupported"
        | "org.freedesktop.login1.NotInControl" => Error::NotAvailable(text),
        "org.freedesktop.login1.BlockedByInhibitorLock"
        | "org.freedesktop.login1.OperationInProgress" => Error::Busy(text),
        _ => Error::from_service(error),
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
        assert_eq!(
            error(zbus::fdo::Error::NotSupported("no swap".into())),
            Error::NotAvailable("no swap".into())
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
