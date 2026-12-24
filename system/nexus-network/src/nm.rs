//! What NetworkManager offers on the system bus.

use std::collections::HashMap;

use nexus_core::Error;
use zbus::proxy::CacheProperties;
use zbus::{Connection, ObjectPath, OwnedObjectPath, OwnedVariant, Variant, proxy};

pub const SERVICE: &str = "org.freedesktop.NetworkManager";
/// The object manager, which knows every object of NetworkManager.
pub const ROOT: &str = "/org/freedesktop";
pub const MANAGER_PATH: &str = "/org/freedesktop/NetworkManager";

pub const MANAGER: &str = "org.freedesktop.NetworkManager";
pub const DEVICE: &str = "org.freedesktop.NetworkManager.Device";
pub const WIRELESS: &str = "org.freedesktop.NetworkManager.Device.Wireless";
pub const WIRED: &str = "org.freedesktop.NetworkManager.Device.Wired";
pub const ACCESS_POINT: &str = "org.freedesktop.NetworkManager.AccessPoint";
pub const ACTIVE: &str = "org.freedesktop.NetworkManager.Connection.Active";
pub const PROFILE: &str = "org.freedesktop.NetworkManager.Settings.Connection";
pub const IP4: &str = "org.freedesktop.NetworkManager.IP4Config";
pub const IP6: &str = "org.freedesktop.NetworkManager.IP6Config";

/// The flag of `Update2` that writes a profile to the disk
/// (NMSettingsUpdate2Flags).
pub const TO_DISK: u32 = 0x1;

/// A connection profile: section, key, value.
pub type Settings = HashMap<String, HashMap<String, OwnedVariant>>;

/// "No object", where NetworkManager wants a path.
pub fn no_object() -> ObjectPath<'static> {
    ObjectPath::from_static_str_unchecked("/")
}

#[proxy(
    interface = "org.freedesktop.NetworkManager",
    default_service = "org.freedesktop.NetworkManager",
    default_path = "/org/freedesktop/NetworkManager"
)]
pub trait Manager {
    #[zbus(allow_interactive_auth)]
    fn activate_connection(
        &self,
        connection: &ObjectPath<'_>,
        device: &ObjectPath<'_>,
        specific_object: &ObjectPath<'_>,
    ) -> zbus::Result<OwnedObjectPath>;

    #[zbus(name = "AddAndActivateConnection2", allow_interactive_auth)]
    fn add_and_activate_connection(
        &self,
        connection: &Settings,
        device: &ObjectPath<'_>,
        specific_object: &ObjectPath<'_>,
        options: HashMap<&str, Variant<'_>>,
    ) -> zbus::Result<(
        OwnedObjectPath,
        OwnedObjectPath,
        HashMap<String, OwnedVariant>,
    )>;

    #[zbus(allow_interactive_auth)]
    fn deactivate_connection(&self, active: &ObjectPath<'_>) -> zbus::Result<()>;

    #[zbus(allow_interactive_auth)]
    fn enable(&self, enable: bool) -> zbus::Result<()>;
}

#[proxy(
    interface = "org.freedesktop.NetworkManager.Settings",
    default_service = "org.freedesktop.NetworkManager",
    default_path = "/org/freedesktop/NetworkManager/Settings"
)]
pub trait Profiles {
    fn get_connection_by_uuid(&self, uuid: &str) -> zbus::Result<OwnedObjectPath>;
}

#[proxy(
    interface = "org.freedesktop.NetworkManager.Settings.Connection",
    default_service = "org.freedesktop.NetworkManager"
)]
pub trait Profile {
    fn get_settings(&self) -> zbus::Result<Settings>;

    #[zbus(allow_interactive_auth)]
    fn update2(
        &self,
        settings: &Settings,
        flags: u32,
        args: HashMap<&str, Variant<'_>>,
    ) -> zbus::Result<HashMap<String, OwnedVariant>>;

    #[zbus(allow_interactive_auth)]
    fn delete(&self) -> zbus::Result<()>;
}

#[proxy(
    interface = "org.freedesktop.NetworkManager.Device.Wireless",
    default_service = "org.freedesktop.NetworkManager"
)]
pub trait Wireless {
    #[zbus(allow_interactive_auth)]
    fn request_scan(&self, options: HashMap<&str, Variant<'_>>) -> zbus::Result<()>;
}

/// The standard interface, declared again because the one in zbus does not let
/// NetworkManager ask for a password when a property is set.
#[proxy(
    interface = "org.freedesktop.DBus.Properties",
    default_service = "org.freedesktop.NetworkManager",
    default_path = "/org/freedesktop/NetworkManager"
)]
pub trait Properties {
    fn get(&self, interface: &str, property: &str) -> zbus::Result<OwnedVariant>;

    fn get_all(&self, interface: &str) -> zbus::Result<HashMap<String, OwnedVariant>>;

    #[zbus(allow_interactive_auth)]
    fn set(&self, interface: &str, property: &str, value: &Variant<'_>) -> zbus::Result<()>;
}

// The proxies never cache: the watcher already follows every object.

pub async fn manager(system: &Connection) -> zbus::Result<ManagerProxy<'static>> {
    ManagerProxy::builder(system)
        .cache_properties(CacheProperties::No)
        .build()
        .await
}

pub async fn profile_by_uuid(system: &Connection, uuid: &str) -> zbus::Result<OwnedObjectPath> {
    ProfilesProxy::builder(system)
        .cache_properties(CacheProperties::No)
        .build()
        .await?
        .get_connection_by_uuid(uuid)
        .await
}

pub async fn profile(system: &Connection, path: &str) -> zbus::Result<ProfileProxy<'static>> {
    ProfileProxy::builder(system)
        .path(path.to_owned())
        .cache_properties(CacheProperties::No)
        .build()
        .await
}

pub async fn wireless(system: &Connection, path: &str) -> zbus::Result<WirelessProxy<'static>> {
    WirelessProxy::builder(system)
        .path(path.to_owned())
        .cache_properties(CacheProperties::No)
        .build()
        .await
}

pub async fn properties(system: &Connection, path: &str) -> zbus::Result<PropertiesProxy<'static>> {
    PropertiesProxy::builder(system)
        .path(path.to_owned())
        .cache_properties(CacheProperties::No)
        .build()
        .await
}

/// Like [`Error::from_service`], but also knows the names of NetworkManager.
pub fn error(error: zbus::Error) -> Error {
    if let zbus::Error::MethodError(name, detail, _) = &error
        && let Some(kind) = name
            .as_str()
            .strip_prefix("org.freedesktop.NetworkManager.")
    {
        let text = detail.clone().unwrap_or_else(|| name.to_string());
        match kind.rsplit('.').next().unwrap_or(kind) {
            "PermissionDenied" => return Error::NotAuthorized(text),
            "NotAllowed" => return Error::Busy(text),
            "UnknownConnection" | "UnknownDevice" | "ConnectionNotActive" => {
                return Error::NotFound(text);
            }
            _ => {}
        }
    }
    Error::from_service(error)
}
