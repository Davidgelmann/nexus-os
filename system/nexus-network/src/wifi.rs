//! Wi-Fi security: what an access point asks for, whether a password can be
//! right, and the profile that NetworkManager needs.

use std::collections::HashMap;

use nexus_core::dict::value;
use nexus_core::{Error, Result};

use crate::nm::Settings;

// Bits of WpaFlags and RsnFlags (NM80211ApSecurityFlags).
const PSK: u32 = 0x100;
const EAP: u32 = 0x200;
const SAE: u32 = 0x400;
const OWE: u32 = 0x800;
const OWE_TRANSITION: u32 = 0x1000;
const EAP_SUITE_B_192: u32 = 0x2000;
/// The bit of Flags (NM80211ApFlags) that says that traffic is encrypted.
const PRIVACY: u32 = 0x1;

const WIFI_SECTION: &str = "802-11-wireless";
const SECURITY_SECTION: &str = "802-11-wireless-security";

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Security {
    None,
    Wep,
    Wpa,
    Wpa3,
    Enterprise,
    Owe,
}

impl Security {
    /// Reads the flags of an access point.
    ///
    /// A network that offers WPA2 and WPA3 together counts as `Wpa`: it accepts
    /// both, so the rules for WPA2 passwords apply. NetworkManager still picks
    /// WPA3 for it when the adapter can.
    pub fn from_flags(flags: u32, wpa: u32, rsn: u32) -> Self {
        let offered = wpa | rsn;
        if offered & PSK != 0 {
            Self::Wpa
        } else if offered & SAE != 0 {
            Self::Wpa3
        } else if offered & (EAP | EAP_SUITE_B_192) != 0 {
            Self::Enterprise
        } else if offered & (OWE | OWE_TRANSITION) != 0 {
            Self::Owe
        } else if offered != 0 {
            // Encrypted with a key exchange that NetworkManager does not name.
            // Like enterprise, a plain password cannot join it.
            Self::Enterprise
        } else if flags & PRIVACY != 0 {
            Self::Wep
        } else {
            Self::None
        }
    }

    /// Whether a saved profile with this security can use an access point with
    /// these flags. NetworkManager has the same rules in
    /// `nm_setting_wireless_ap_security_compatible`.
    pub fn accepts(self, flags: u32, wpa: u32, rsn: u32) -> bool {
        let offered = wpa | rsn;
        let only_privacy = offered == 0 && flags & PRIVACY != 0;
        match self {
            Self::None => {
                (offered == 0 && !only_privacy) || wpa == OWE_TRANSITION || rsn == OWE_TRANSITION
            }
            Self::Wep => only_privacy,
            Self::Wpa => offered & PSK != 0,
            Self::Wpa3 => offered & SAE != 0,
            Self::Owe => offered & (OWE | OWE_TRANSITION) != 0,
            // Dynamic WEP has only the privacy bit.
            Self::Enterprise => offered & (EAP | EAP_SUITE_B_192) != 0 || only_privacy,
        }
    }

    /// How well a network with this security protects its users. A saved
    /// profile never moves to a lower one.
    pub fn protection(self) -> u8 {
        match self {
            Self::None => 0,
            // Encrypted, but anyone can offer a network with the same name.
            Self::Owe => 1,
            Self::Wep => 2,
            Self::Wpa => 3,
            Self::Wpa3 => 4,
            Self::Enterprise => 5,
        }
    }

    /// Which one of several networks with the same name to show and join: the
    /// best protected one that a password can join. Enterprise cannot be set
    /// up, but it still goes before an open network that only looks like it.
    pub fn preference(self) -> u8 {
        match self {
            Self::None => 0,
            Self::Owe => 1,
            Self::Enterprise => 2,
            Self::Wep => 3,
            Self::Wpa => 4,
            Self::Wpa3 => 5,
        }
    }

    /// Reads the security of a saved profile.
    pub fn from_settings(settings: &Settings) -> Self {
        let Some(section) = settings.get(SECURITY_SECTION) else {
            return Self::None;
        };
        match section
            .get("key-mgmt")
            .and_then(|value| <&str>::try_from(value).ok())
        {
            Some("none") => Self::Wep,
            Some("wpa-psk") => Self::Wpa,
            Some("sae") => Self::Wpa3,
            Some("owe") => Self::Owe,
            // wpa-eap, wpa-eap-suite-b-192 and ieee8021x.
            _ => Self::Enterprise,
        }
    }

    pub fn name(self) -> &'static str {
        match self {
            Self::None => "none",
            Self::Wep => "wep",
            Self::Wpa => "wpa",
            Self::Wpa3 => "wpa3",
            Self::Enterprise => "enterprise",
            Self::Owe => "owe",
        }
    }

    /// Refuses a password that cannot be right, before anything is saved. The
    /// messages never repeat the password.
    pub fn check_password(self, password: &str) -> Result<()> {
        let hexadecimal = password.bytes().all(|byte| byte.is_ascii_hexdigit());
        let problem = match (self, password.len()) {
            (Self::Enterprise, _) => {
                return Err(Error::Failed(
                    "networks with enterprise sign-in cannot be set up yet".into(),
                ));
            }
            (Self::None | Self::Owe, 0) => return Ok(()),
            // Joining anyway would send traffic in the clear to a network that
            // the user believes to be protected.
            (Self::None | Self::Owe, _) => "this network is open and takes no password",
            (_, 0) => "this network needs a password",
            (Self::Wpa, 8..=63) | (Self::Wpa3, _) => return Ok(()),
            (Self::Wpa, 64) if hexadecimal => return Ok(()),
            (Self::Wpa, _) => "the password must have 8 to 63 characters, or 64 hexadecimal digits",
            (Self::Wep, 5 | 13) => return Ok(()),
            (Self::Wep, 10 | 26) if hexadecimal => return Ok(()),
            (Self::Wep, _) => {
                "the WEP key must have 5 or 13 characters, or 10 or 26 hexadecimal digits"
            }
        };
        Err(Error::InvalidArgument(problem.into()))
    }

    fn key_management(self) -> Option<&'static str> {
        match self {
            // Enterprise never gets past check_password.
            Self::None | Self::Enterprise => None,
            Self::Wep => Some("none"),
            Self::Wpa => Some("wpa-psk"),
            Self::Wpa3 => Some("sae"),
            Self::Owe => Some("owe"),
        }
    }
}

/// The profile of a network that was not saved before. NetworkManager fills in
/// the rest.
pub fn new_profile(
    name: &str,
    ssid: &[u8],
    security: Security,
    password: &str,
    hidden: bool,
) -> Settings {
    let connection = HashMap::from([
        ("id".to_owned(), value(name)),
        ("type".to_owned(), value(WIFI_SECTION)),
    ]);
    let wifi = HashMap::from([
        ("ssid".to_owned(), value(ssid.to_vec())),
        ("mode".to_owned(), value("infrastructure")),
    ]);
    let mut settings = Settings::from([
        ("connection".to_owned(), connection),
        (WIFI_SECTION.to_owned(), wifi),
    ]);
    if hidden {
        set_hidden(&mut settings);
    }
    set_password(&mut settings, security, password);
    settings
}

/// Marks the network as one that hides its name.
pub fn set_hidden(settings: &mut Settings) {
    settings
        .entry(WIFI_SECTION.to_owned())
        .or_default()
        .insert("hidden".to_owned(), value(true));
}

/// Puts the password, and the security that it belongs to, into a profile.
pub fn set_password(settings: &mut Settings, security: Security, password: &str) {
    let Some(key_management) = security.key_management() else {
        settings.remove(SECURITY_SECTION);
        return;
    };
    let old = Security::from_settings(settings);
    let section = settings.entry(SECURITY_SECTION.to_owned()).or_default();
    if old != security {
        // The network has changed. Options for the old security would only
        // make the profile invalid.
        section.clear();
        settings.remove("802-1x");
    }
    let section = settings.entry(SECURITY_SECTION.to_owned()).or_default();
    let mut set = |key: &str, new| section.insert(key.to_owned(), new);
    set("key-mgmt", value(key_management));
    match security {
        Security::Wpa | Security::Wpa3 => {
            set("psk", value(password));
            // 0 lets NetworkManager keep the secret. NEXUS has no secret agent
            // that could answer when it is asked for.
            set("psk-flags", value(0u32));
        }
        Security::Wep => {
            set("auth-alg", value("open"));
            set("wep-tx-keyidx", value(0u32));
            set("wep-key0", value(password));
            set("wep-key-type", value(1u32));
            set("wep-key-flags", value(0u32));
        }
        Security::None | Security::Enterprise | Security::Owe => {}
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const CCMP: u32 = 0x88;

    #[test]
    fn reads_access_point_flags() {
        let cases = [
            ((0, 0, 0), "none"),
            // WPS alone does not encrypt.
            ((2, 0, 0), "none"),
            ((1, 0, 0), "wep"),
            ((1, 0x44 | PSK, 0), "wpa"),
            ((1, 0, CCMP | PSK), "wpa"),
            ((1, 0x44 | PSK, CCMP | PSK), "wpa"),
            // WPA2 and WPA3 together.
            ((1, 0, CCMP | PSK | SAE), "wpa"),
            ((1, 0, CCMP | SAE), "wpa3"),
            ((1, 0, CCMP | EAP), "enterprise"),
            ((1, 0, CCMP | EAP_SUITE_B_192), "enterprise"),
            ((1, 0, CCMP | PSK | EAP), "wpa"),
            ((1, 0, CCMP | OWE), "owe"),
            ((0, 0, OWE_TRANSITION), "owe"),
            ((1, 0, CCMP), "enterprise"),
        ];
        for ((flags, wpa, rsn), name) in cases {
            let security = Security::from_flags(flags, wpa, rsn);
            assert_eq!(security.name(), name, "{flags:#x} {wpa:#x} {rsn:#x}");
        }
    }

    #[test]
    fn profiles_accept_only_their_own_security() {
        let radios = [
            (0, 0, 0),
            (1, 0, 0),
            (1, 0, CCMP | PSK),
            (1, 0, CCMP | PSK | SAE),
            (1, 0, CCMP | SAE),
            (1, 0, CCMP | EAP),
            (1, 0, CCMP | OWE),
            (0, 0, OWE_TRANSITION),
        ];
        for (security, expected) in [
            (Security::None, [1, 0, 0, 0, 0, 0, 0, 1]),
            (Security::Wep, [0, 1, 0, 0, 0, 0, 0, 0]),
            (Security::Wpa, [0, 0, 1, 1, 0, 0, 0, 0]),
            (Security::Wpa3, [0, 0, 0, 1, 1, 0, 0, 0]),
            (Security::Enterprise, [0, 1, 0, 0, 0, 1, 0, 0]),
            (Security::Owe, [0, 0, 0, 0, 0, 0, 1, 1]),
        ] {
            let accepted =
                radios.map(|(flags, wpa, rsn)| u8::from(security.accepts(flags, wpa, rsn)));
            assert_eq!(accepted, expected, "{security:?}");
        }
    }

    #[test]
    fn checks_password_lengths() {
        let ok = |security: Security, password: &str| security.check_password(password).is_ok();
        assert!(!ok(Security::Wpa, ""));
        assert!(!ok(Security::Wpa, "1234567"));
        assert!(ok(Security::Wpa, "12345678"));
        assert!(ok(Security::Wpa, &"x".repeat(63)));
        assert!(!ok(Security::Wpa, &"x".repeat(64)));
        assert!(ok(Security::Wpa, &"aF".repeat(32)));
        assert!(!ok(Security::Wpa, &"a".repeat(65)));
        // Bytes count, not characters.
        assert!(ok(Security::Wpa, "éééé"));
        assert!(ok(Security::Wpa3, "x"));
        assert!(!ok(Security::Wpa3, ""));
        assert!(ok(Security::Wep, "abcde"));
        assert!(ok(Security::Wep, "0123456789"));
        assert!(!ok(Security::Wep, "012345678z"));
        assert!(ok(Security::None, ""));
        assert!(!ok(Security::None, "12345678"));
        assert!(!ok(Security::Owe, "12345678"));
        assert!(!ok(Security::Enterprise, "12345678"));
    }

    #[test]
    fn errors_do_not_repeat_the_password() {
        let error = Security::Wpa.check_password("s3cret").unwrap_err();
        assert!(matches!(error, Error::InvalidArgument(_)));
        assert!(!error.message().contains("s3cret"));
    }

    fn text<'a>(settings: &'a Settings, section: &str, key: &str) -> Option<&'a str> {
        settings
            .get(section)?
            .get(key)
            .and_then(|value| value.try_into().ok())
    }

    #[test]
    fn builds_a_profile_for_each_security() {
        for (security, key_management) in [
            (Security::None, None),
            (Security::Wep, Some("none")),
            (Security::Wpa, Some("wpa-psk")),
            (Security::Wpa3, Some("sae")),
            (Security::Owe, Some("owe")),
        ] {
            let profile = new_profile("Home", b"Home", security, "12345678", false);
            assert_eq!(text(&profile, SECURITY_SECTION, "key-mgmt"), key_management);
            assert_eq!(Security::from_settings(&profile), security);
            assert!(!profile[WIFI_SECTION].contains_key("hidden"));
        }
    }

    #[test]
    fn keeps_the_bytes_of_the_name() {
        let profile = new_profile("caf\u{fffd}", b"caf\xe9", Security::None, "", true);
        let ssid = Vec::<u8>::try_from(profile[WIFI_SECTION]["ssid"].clone()).unwrap();
        assert_eq!(ssid, b"caf\xe9");
        assert!(profile[WIFI_SECTION].contains_key("hidden"));
    }

    #[test]
    fn a_new_password_keeps_other_options() {
        let mut profile = new_profile("Home", b"Home", Security::Wpa, "old password", false);
        let section = profile.get_mut(SECURITY_SECTION).unwrap();
        section.insert("pmf".into(), value(3));
        section.insert("psk-flags".into(), value(1u32));
        set_password(&mut profile, Security::Wpa, "new password");
        assert_eq!(
            text(&profile, SECURITY_SECTION, "psk"),
            Some("new password")
        );
        assert!(profile[SECURITY_SECTION].contains_key("pmf"));
        assert_eq!(
            u32::try_from(&profile[SECURITY_SECTION]["psk-flags"]).unwrap(),
            0
        );

        set_password(&mut profile, Security::Wpa3, "new password");
        assert_eq!(text(&profile, SECURITY_SECTION, "key-mgmt"), Some("sae"));
        assert!(!profile[SECURITY_SECTION].contains_key("pmf"));
    }

    /// NetworkManager checks a profile when it is saved, even without Wi-Fi.
    #[tokio::test]
    #[ignore = "needs root and namespaces, see the README"]
    async fn the_real_networkmanager_accepts_the_profiles() {
        let buses = nexus_core::testing::TestBuses::start();
        let _manager = crate::real::RealNetworkManager::start(&buses).await;
        let system = buses.system_client().await;
        for (security, password) in [
            (Security::None, ""),
            (Security::Wep, "abcde"),
            (Security::Wep, "0123456789"),
            (Security::Wpa, "12345678"),
            (Security::Wpa, &"aF".repeat(32)),
            (Security::Wpa3, "short"),
            (Security::Owe, ""),
        ] {
            security.check_password(password).unwrap();
            for hidden in [false, true] {
                let profile = new_profile("Home", b"caf\xe9", security, password, hidden);
                let path: zbus::OwnedObjectPath = system
                    .call_method(
                        Some(crate::nm::SERVICE),
                        "/org/freedesktop/NetworkManager/Settings",
                        Some("org.freedesktop.NetworkManager.Settings"),
                        "AddConnection",
                        &(&profile,),
                    )
                    .await
                    .unwrap_or_else(|error| panic!("{security:?} {password}: {error}"))
                    .body()
                    .deserialize()
                    .unwrap();
                let saved = crate::nm::profile(&system, &path).await.unwrap();
                let settings = saved.get_settings().await.unwrap();
                assert_eq!(Security::from_settings(&settings), security);
                let read = crate::model::Profile::from_settings(&settings);
                assert_eq!(read.ssid, b"caf\xe9");
                assert!(read.joins);

                // Another password, the way a saved profile gets one.
                let mut settings = settings;
                set_password(&mut settings, security, password);
                saved.update2(&settings, 0, HashMap::new()).await.unwrap();
            }
        }
    }
}
