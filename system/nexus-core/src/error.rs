//! The errors that cross the bus. `system/interfaces/README.md` lists them.

/// A failure that a client can react to. The text is for logs and details.
#[derive(Clone, Debug, PartialEq, zbus::DBusError)]
#[zbus(prefix = "io.github.davidgelmann.Nexus1.Error")]
pub enum Error {
    /// An error of the bus itself or of a service below.
    #[zbus(error)]
    ZBus(zbus::Error),
    /// The hardware or service below is missing.
    NotAvailable(String),
    NotAuthorized(String),
    InvalidArgument(String),
    NotFound(String),
    Busy(String),
    Cancelled(String),
    Failed(String),
}

pub type Result<T> = std::result::Result<T, Error>;

impl Error {
    /// Turns an error of a system service into one that clients know, so that
    /// no error name outside the contract reaches them.
    pub fn from_service(error: zbus::Error) -> Self {
        use zbus::DBusError;
        // zbus has its own variant for the standard names.
        let (name, detail) = match &error {
            zbus::Error::MethodError(name, detail, _) => (name.to_string(), detail.clone()),
            zbus::Error::FDO(standard) => (
                standard.name().to_string(),
                standard.description().map(str::to_owned),
            ),
            _ => return Self::Failed(error.to_string()),
        };
        let text = detail.unwrap_or_else(|| name.clone());
        if name.starts_with("org.freedesktop.DBus.Error.Spawn.") {
            // The bus could not start the service.
            return Self::NotAvailable(text);
        }
        match name.as_str() {
            "org.freedesktop.DBus.Error.ServiceUnknown"
            | "org.freedesktop.DBus.Error.NameHasNoOwner"
            | "org.freedesktop.DBus.Error.NoReply"
            | "org.freedesktop.DBus.Error.Disconnected"
            | "org.freedesktop.DBus.Error.TimedOut" => Self::NotAvailable(text),
            "org.freedesktop.DBus.Error.AccessDenied"
            | "org.freedesktop.DBus.Error.AuthFailed"
            | "org.freedesktop.DBus.Error.InteractiveAuthorizationRequired" => {
                Self::NotAuthorized(text)
            }
            "org.freedesktop.DBus.Error.InvalidArgs" => Self::InvalidArgument(text),
            "org.freedesktop.DBus.Error.UnknownObject" => Self::NotFound(text),
            _ => Self::Failed(text),
        }
    }

    /// The D-Bus name, as `JobFinished` reports it.
    pub fn dbus_name(&self) -> String {
        use zbus::DBusError;
        match self {
            Self::ZBus(_) => "io.github.davidgelmann.Nexus1.Error.Failed".to_owned(),
            _ => self.name().to_string(),
        }
    }

    /// The text without the D-Bus name.
    pub fn message(&self) -> String {
        match self {
            Self::ZBus(error) => error.to_string(),
            Self::NotAvailable(text)
            | Self::NotAuthorized(text)
            | Self::InvalidArgument(text)
            | Self::NotFound(text)
            | Self::Busy(text)
            | Self::Cancelled(text)
            | Self::Failed(text) => text.clone(),
        }
    }
}

impl From<std::io::Error> for Error {
    fn from(error: std::io::Error) -> Self {
        Self::Failed(error.to_string())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn names_follow_the_contract() {
        let error = Error::Busy("one job is running".into());
        assert_eq!(
            error.dbus_name(),
            "io.github.davidgelmann.Nexus1.Error.Busy"
        );
        assert_eq!(error.message(), "one job is running");
    }

    #[test]
    fn standard_errors_keep_their_meaning() {
        use zbus::fdo;
        let translate = |error: fdo::Error| Error::from_service(error.into());
        assert_eq!(
            translate(fdo::Error::ServiceUnknown("gone".into())),
            Error::NotAvailable("gone".into())
        );
        for failed_start in [
            fdo::Error::SpawnChildExited("gone".into()),
            fdo::Error::SpawnServiceNotFound("gone".into()),
            fdo::Error::SpawnExecFailed("gone".into()),
        ] {
            assert_eq!(translate(failed_start), Error::NotAvailable("gone".into()));
        }
        assert_eq!(
            translate(fdo::Error::AccessDenied("no".into())),
            Error::NotAuthorized("no".into())
        );
        assert_eq!(
            translate(fdo::Error::NoMemory("full".into())),
            Error::Failed("full".into())
        );
    }

    #[test]
    fn local_failures_become_failed() {
        let error = Error::from_service(zbus::Error::InvalidReply);
        assert!(matches!(error, Error::Failed(_)));
    }
}
