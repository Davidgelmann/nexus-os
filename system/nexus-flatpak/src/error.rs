//! Turns GLib errors into those of the contract.

use libflatpak::{gio, glib};
use nexus_core::Error;

/// libflatpak passes on errors of its own, of GIO and of the system helper.
pub fn from_glib(error: &glib::Error) -> Error {
    let text = message(error);
    if let Some(kind) = error.kind::<libflatpak::Error>() {
        use libflatpak::Error as Kind;
        return match kind {
            Kind::RemoteNotFound
            | Kind::RefNotFound
            | Kind::RuntimeNotFound
            | Kind::NotInstalled => Error::NotFound(text),
            Kind::AlreadyInstalled
            | Kind::DifferentRemote
            | Kind::InvalidRef
            | Kind::InvalidName => Error::InvalidArgument(text),
            Kind::PermissionDenied | Kind::AuthenticationFailed | Kind::NotAuthorized => {
                Error::NotAuthorized(text)
            }
            _ => Error::Failed(text),
        };
    }
    if let Some(kind) = error.kind::<gio::DBusError>() {
        use gio::DBusError as Kind;
        return match kind {
            // The system helper is missing or does not start.
            Kind::ServiceUnknown
            | Kind::NameHasNoOwner
            | Kind::NoReply
            | Kind::Disconnected
            | Kind::SpawnServiceNotFound
            | Kind::SpawnExecFailed
            | Kind::SpawnChildExited
            | Kind::SpawnFailed => Error::NotAvailable(text),
            // The person cancelled the password dialog, or may not do it.
            Kind::AccessDenied | Kind::AuthFailed => Error::NotAuthorized(text),
            _ => Error::Failed(text),
        };
    }
    match error.kind::<gio::IOErrorEnum>() {
        Some(gio::IOErrorEnum::Cancelled) => Error::Cancelled(text),
        Some(gio::IOErrorEnum::PermissionDenied) => Error::NotAuthorized(text),
        _ => Error::Failed(text),
    }
}

/// The text without the prefix that GDBus adds to errors of other programs.
pub fn message(error: &glib::Error) -> String {
    let text = error.message();
    text.strip_prefix("GDBus.Error:")
        .and_then(|rest| rest.split_once(": "))
        .map_or(text, |(_, rest)| rest)
        .to_owned()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn maps_the_kinds() {
        let not_found = glib::Error::new(libflatpak::Error::RefNotFound, "no such ref");
        assert_eq!(from_glib(&not_found), Error::NotFound("no such ref".into()));
        let denied = glib::Error::new(
            gio::DBusError::AccessDenied,
            "GDBus.Error:org.freedesktop.DBus.Error.AccessDenied: Not allowed: really",
        );
        assert_eq!(
            from_glib(&denied),
            Error::NotAuthorized("Not allowed: really".into())
        );
        let missing = glib::Error::new(gio::DBusError::ServiceUnknown, "nobody");
        assert!(matches!(from_glib(&missing), Error::NotAvailable(_)));
        let cancelled = glib::Error::new(gio::IOErrorEnum::Cancelled, "stop");
        assert!(matches!(from_glib(&cancelled), Error::Cancelled(_)));
        let space = glib::Error::new(libflatpak::Error::OutOfSpace, "full");
        assert_eq!(from_glib(&space), Error::Failed("full".into()));
    }
}
