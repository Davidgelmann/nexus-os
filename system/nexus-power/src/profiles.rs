//! Power profiles, from power-profiles-daemon.
//!
//! Version 0.20 moved the service from `net.hadess.PowerProfiles` to the name
//! below. Ubuntu 26.04 has 0.30, which offers both, so only the new one is used.

use nexus_core::{Dict, Error, Result};
use zbus::{Connection, Variant};

use crate::bus::{PropertiesProxy, answer, service_error, take};
use crate::state::{Profiles, Shared, Snapshot};
use crate::watch::Source;

const INTERFACE: &str = "org.freedesktop.UPower.PowerProfiles";
/// The profiles of the contract, in the order in which they are shown.
const KNOWN: [&str; 3] = ["power-saver", "balanced", "performance"];

#[derive(Debug)]
pub struct PowerProfiles;

impl Source for PowerProfiles {
    const NAME: &'static str = "org.freedesktop.UPower.PowerProfiles";
    const PATH: &'static str = "/org/freedesktop/UPower/PowerProfiles";
    type Data = Profiles;

    async fn load(system: &Connection) -> Result<Profiles> {
        let found = answer(async { proxy(system).await?.get_all(INTERFACE).await }).await?;
        Ok(profiles(found))
    }

    fn apply(snapshot: &mut Snapshot, data: Option<Profiles>) {
        snapshot.profiles = data.unwrap_or_default();
    }
}

async fn proxy(system: &Connection) -> zbus::Result<PropertiesProxy<'static>> {
    PropertiesProxy::new(system, PowerProfiles::NAME, PowerProfiles::PATH).await
}

/// Activates `profile`, asking for a password if the system wants one.
pub async fn activate(system: &Connection, shared: &Shared, profile: &str) -> Result<()> {
    let supported = shared.read().await.profiles.supported.clone();
    if supported.is_empty() {
        return Err(Error::NotAvailable("there are no power profiles".into()));
    }
    if !supported.iter().any(|name| name == profile) {
        return Err(Error::InvalidArgument(format!(
            "this computer supports the profiles {}",
            supported.join(", ")
        )));
    }
    let proxy = proxy(system).await.map_err(service_error)?;
    proxy
        .set(INTERFACE, "ActiveProfile", &Variant::from(profile))
        .await
        .map_err(service_error)?;
    let data = PowerProfiles::load(system).await?;
    shared
        .update_except("Profile", |snapshot| snapshot.profiles = data)
        .await;
    Ok(())
}

fn profiles(mut found: Dict) -> Profiles {
    let offered: Vec<String> = take::<Vec<Dict>>(&mut found, "Profiles")
        .unwrap_or_default()
        .into_iter()
        .filter_map(|mut profile| take(&mut profile, "Profile"))
        .collect();
    let supported: Vec<String> = KNOWN
        .into_iter()
        .filter(|known| offered.iter().any(|name| name == known))
        .map(str::to_owned)
        .collect();
    let active: String = take(&mut found, "ActiveProfile").unwrap_or_default();
    Profiles {
        active: if supported.contains(&active) {
            active
        } else {
            String::new()
        },
        supported,
    }
}

#[cfg(test)]
mod tests {
    use nexus_core::dict;

    use super::*;

    #[test]
    fn keeps_known_profiles_in_order() {
        let offered = ["performance", "turbo", "balanced"].map(|name| dict! { "Profile" => name });
        let found = dict! { "ActiveProfile" => "balanced", "Profiles" => Vec::from(offered) };
        let result = profiles(found);
        assert_eq!(result.active, "balanced");
        assert_eq!(result.supported, ["balanced", "performance"]);
    }

    #[test]
    fn an_unknown_active_profile_is_empty() {
        let found = dict! {
            "ActiveProfile" => "turbo",
            "Profiles" => vec![dict! { "Profile" => "balanced" }],
        };
        assert_eq!(profiles(found).active, "");
        assert_eq!(profiles(dict! {}), Profiles::default());
    }
}
