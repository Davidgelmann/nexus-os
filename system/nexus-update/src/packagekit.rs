//! The parts of the PackageKit 1.3 D-Bus interface that this service uses.
//!
//! PackageKit sends its enumerations as plain numbers. The values here are
//! those of `lib/packagekit-glib2/pk-enum.h`.

use nexus_core::Error;
use zbus::{OwnedObjectPath, fdo, proxy};

pub const NAME: &str = "org.freedesktop.PackageKit";
pub const PATH: &str = "/org/freedesktop/PackageKit";
pub const OFFLINE_INTERFACE: &str = "org.freedesktop.PackageKit.Offline";
pub const TRANSACTION_INTERFACE: &str = "org.freedesktop.PackageKit.Transaction";

/// `PK_ROLE_ENUM_REFRESH_CACHE`
pub const ROLE_REFRESH_CACHE: u32 = 13;
/// The bit of `PK_FILTER_ENUM_NONE`: all packages.
pub const FILTER_NONE: u64 = 1 << 1;
/// The bit of `PK_TRANSACTION_FLAG_ENUM_ONLY_TRUSTED`.
pub const FLAG_ONLY_TRUSTED: u64 = 1 << 1;
/// The bit of `PK_TRANSACTION_FLAG_ENUM_ONLY_DOWNLOAD`.
pub const FLAG_ONLY_DOWNLOAD: u64 = 1 << 3;

#[proxy(
    interface = "org.freedesktop.PackageKit",
    default_service = "org.freedesktop.PackageKit",
    default_path = "/org/freedesktop/PackageKit"
)]
pub trait PackageKit {
    fn create_transaction(&self) -> zbus::Result<OwnedObjectPath>;
    fn get_time_since_action(&self, role: u32) -> zbus::Result<u32>;

    #[zbus(property(emits_changed_signal = "false"))]
    fn backend_name(&self) -> zbus::Result<String>;

    #[zbus(signal)]
    fn updates_changed(&self) -> zbus::Result<()>;
    #[zbus(signal)]
    fn repo_list_changed(&self) -> zbus::Result<()>;
    #[zbus(signal)]
    fn installed_changed(&self) -> zbus::Result<()>;
}

#[proxy(
    interface = "org.freedesktop.PackageKit.Offline",
    default_service = "org.freedesktop.PackageKit",
    default_path = "/org/freedesktop/PackageKit"
)]
pub trait Offline {
    #[zbus(allow_interactive_auth)]
    fn trigger(&self, action: &str) -> zbus::Result<()>;
    /// For work that the user did not just ask for: never shows a dialog.
    #[zbus(name = "Trigger")]
    fn trigger_quietly(&self, action: &str) -> zbus::Result<()>;
    #[zbus(allow_interactive_auth)]
    fn cancel(&self) -> zbus::Result<()>;

    #[zbus(property(emits_changed_signal = "false"))]
    fn update_prepared(&self) -> zbus::Result<bool>;
    #[zbus(property(emits_changed_signal = "false"))]
    fn update_triggered(&self) -> zbus::Result<bool>;
}

#[proxy(
    interface = "org.freedesktop.PackageKit.Transaction",
    default_service = "org.freedesktop.PackageKit"
)]
pub trait Transaction {
    fn set_hints(&self, hints: &[String]) -> zbus::Result<()>;
    fn refresh_cache(&self, force: bool) -> zbus::Result<()>;
    fn get_updates(&self, filter: u64) -> zbus::Result<()>;
    fn update_packages(&self, transaction_flags: u64, package_ids: &[String]) -> zbus::Result<()>;
    fn cancel(&self) -> zbus::Result<()>;
}

/// `PkInfoEnum` of an entry of `GetUpdates`, as a `kind` of the contract.
/// `None` is something that comes along with the updates, for example a new
/// dependency, but is no update itself.
pub fn update_kind(info: u32) -> Option<&'static str> {
    match info {
        8 | 26 => Some("security"), // security, critical
        6 | 7 => Some("bugfix"),    // bugfix, important
        4 => Some("enhancement"),
        3 | 5 => Some("normal"), // low, normal
        9 => Some("blocked"),
        _ => None,
    }
}

/// `PkStatusEnum` as a short, stable word.
pub fn stage(status: u32) -> &'static str {
    match status {
        1 | 30 => "waiting",
        6 => "removing",
        7 | 20..=25 => "refreshing",
        8 => "downloading",
        9 | 10 | 12 | 16 | 35 => "installing",
        11 | 18 | 36 => "finishing",
        14 => "verifying",
        19 => "cancelling",
        31 => "authorizing",
        _ => "preparing",
    }
}

/// `Percentage` as a fraction. PackageKit uses 101 for "unknown".
pub fn fraction(percentage: u32) -> f64 {
    if percentage > 100 {
        -1.0
    } else {
        f64::from(percentage) / 100.0
    }
}

/// Whether `PkRestartEnum` asks for a restart of the computer.
pub fn is_system_restart(restart: u32) -> bool {
    matches!(restart, 4 | 6) // system, security-system
}

/// The error of a transaction that did not succeed, from `PkExitEnum` and the
/// `PkErrorEnum` that came with it.
pub fn failure(exit: u32, error: Option<(u32, String)>) -> Error {
    const UNTRUSTED: &str = "Refused: a package or its source is not signed by a trusted key. \
                             NEXUS never installs such packages.";
    let (code, details) = error.unwrap_or_default();
    let details = details.trim();
    let text = |fallback: &str| {
        if details.is_empty() {
            fallback.to_owned()
        } else {
            details.to_owned()
        }
    };
    match (exit, code) {
        // cancelled, or the transaction-cancelled error
        // What comes with it only lists the interrupted downloads.
        (3, _) | (_, 17) => Error::Cancelled("the job was cancelled".into()),
        (_, 48) => Error::NotAuthorized(text("the request was not authorized")),
        // gpg-failure, bad and missing signature, unsigned repository; or the
        // exits key-required and need-untrusted
        (_, 5 | 30 | 31 | 50 | 51) | (4 | 8, _) => {
            Error::Failed(format!("{UNTRUSTED} {details}").trim_end().to_owned())
        }
        // cannot-get-lock, cancelled-priority, lock-required
        (_, 26 | 65 | 67) | (9, _) => {
            Error::Busy(text("another program is changing packages right now"))
        }
        _ => Error::Failed(text(&format!("PackageKit stopped with exit code {exit}"))),
    }
}

/// Turns the error of a call into one of the contract.
///
/// zbus 6.8 reports the standard bus errors as [`zbus::Error::FDO`], which
/// [`Error::from_service`] does not look into. PackageKit also has names of
/// its own, some of them generated by GLib.
pub fn call_error(error: zbus::Error) -> Error {
    match &error {
        zbus::Error::FDO(standard) => match &**standard {
            fdo::Error::ServiceUnknown(text)
            | fdo::Error::NameHasNoOwner(text)
            | fdo::Error::NoReply(text)
            | fdo::Error::Disconnected(text)
            | fdo::Error::SpawnExecFailed(text)
            | fdo::Error::SpawnChildExited(text)
            | fdo::Error::SpawnChildSignaled(text)
            | fdo::Error::SpawnFailed(text)
            | fdo::Error::SpawnServiceNotFound(text)
            | fdo::Error::TimedOut(text) => Error::NotAvailable(text.clone()),
            fdo::Error::AccessDenied(text)
            | fdo::Error::AuthFailed(text)
            | fdo::Error::InteractiveAuthorizationRequired(text) => {
                Error::NotAuthorized(text.clone())
            }
            _ => Error::Failed(error.to_string()),
        },
        zbus::Error::MethodError(name, text, _) => match name.as_str() {
            // PK_ENGINE_ERROR_DENIED, which has no registered name.
            "org.gtk.GDBus.UnmappedGError.Quark._pk_2dengine_2derror_2dquark.Code0"
            | "org.freedesktop.PackageKit.Transaction.Denied"
            | "org.freedesktop.PackageKit.Transaction.RefusedByPolicy" => {
                Error::NotAuthorized(text.clone().unwrap_or_default())
            }
            _ => Error::from_service(error),
        },
        _ => Error::from_service(error),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn maps_numbers() {
        assert_eq!(update_kind(8), Some("security"));
        assert_eq!(update_kind(9), Some("blocked"));
        assert_eq!(update_kind(27), None, "a new dependency is no update");
        assert_eq!(stage(31), "authorizing");
        assert_eq!(fraction(101), -1.0);
        assert_eq!(fraction(50), 0.5);
        assert!(is_system_restart(4) && !is_system_restart(3));
    }

    #[test]
    fn explains_failures() {
        let error = |exit, code, text: &str| failure(exit, Some((code, text.to_owned())));
        assert!(matches!(error(3, 17, "x"), Error::Cancelled(_)));
        assert!(matches!(error(2, 48, "x"), Error::NotAuthorized(_)));
        assert!(matches!(error(2, 26, "x"), Error::Busy(_)));
        assert_eq!(error(2, 2, "no net"), Error::Failed("no net".into()));
        for untrusted in [error(2, 50, "tiny"), failure(8, None), failure(4, None)] {
            assert!(
                untrusted.message().contains("never installs"),
                "{untrusted:?}"
            );
        }
        assert!(matches!(failure(2, None), Error::Failed(_)));
    }

    #[test]
    fn maps_standard_bus_errors() {
        let missing = zbus::Error::FDO(Box::new(fdo::Error::ServiceUnknown("gone".into())));
        assert_eq!(call_error(missing), Error::NotAvailable("gone".into()));
    }
}
