//! Checks of names that come from clients. They follow the rules of Flatpak
//! itself (`flatpak-ref-utils.c`), so nothing odd reaches paths or libflatpak.

use nexus_core::{Error, Result};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
    App,
    Runtime,
}

/// A full ref such as `app/org.gnome.Maps/x86_64/stable`.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Reference<'a> {
    pub kind: Kind,
    pub id: &'a str,
    pub arch: &'a str,
    pub branch: &'a str,
}

impl<'a> Reference<'a> {
    pub fn parse(text: &'a str) -> Result<Self> {
        let invalid = || Error::InvalidArgument(format!("{text:?} is not a full Flatpak ref"));
        let mut parts = text.split('/');
        let (Some(kind), Some(id), Some(arch), Some(branch), None) = (
            parts.next(),
            parts.next(),
            parts.next(),
            parts.next(),
            parts.next(),
        ) else {
            return Err(invalid());
        };
        let kind = match kind {
            "app" => Kind::App,
            "runtime" => Kind::Runtime,
            _ => return Err(invalid()),
        };
        if !is_id(id) || !is_arch(arch) || !is_branch(branch) {
            return Err(invalid());
        }
        Ok(Self {
            kind,
            id,
            arch,
            branch,
        })
    }
}

pub fn check_id(id: &str) -> Result<()> {
    if is_id(id) {
        Ok(())
    } else {
        Err(Error::InvalidArgument(format!(
            "{id:?} is not a Flatpak application ID"
        )))
    }
}

/// libflatpak takes a remote that starts with `file:` as a path, so only plain
/// names may pass.
pub fn check_remote(name: &str) -> Result<()> {
    let plain = |byte: u8| byte.is_ascii_alphanumeric() || b"_-.".contains(&byte);
    let valid = !name.is_empty()
        && name.len() <= 255
        && !name.starts_with(['.', '-'])
        && name.bytes().all(plain);
    if valid {
        Ok(())
    } else {
        Err(Error::InvalidArgument(format!(
            "{name:?} is not the name of a Flatpak remote"
        )))
    }
}

/// At least three elements. None starts with a digit, and only the last one may
/// contain a dash.
fn is_id(id: &str) -> bool {
    if id.len() > 255 {
        return false;
    }
    let elements: Vec<&str> = id.split('.').collect();
    let last = elements.len() - 1;
    elements.len() >= 3
        && elements.iter().enumerate().all(|(index, element)| {
            let allowed = |byte: u8| {
                byte.is_ascii_alphanumeric() || byte == b'_' || (byte == b'-' && index == last)
            };
            !element.is_empty()
                && !element.starts_with(|first: char| first.is_ascii_digit())
                && element.bytes().all(allowed)
        })
}

fn is_arch(arch: &str) -> bool {
    !arch.is_empty()
        && arch.len() <= 64
        && arch
            .bytes()
            .all(|byte| byte.is_ascii_alphanumeric() || byte == b'_')
}

fn is_branch(branch: &str) -> bool {
    !branch.is_empty()
        && branch.len() <= 255
        && !branch.starts_with('.')
        && branch
            .bytes()
            .all(|byte| byte.is_ascii_alphanumeric() || b"_-.".contains(&byte))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_full_refs() {
        let reference = Reference::parse("app/org.gnome.Maps/x86_64/stable").unwrap();
        assert_eq!(reference.kind, Kind::App);
        assert_eq!(reference.id, "org.gnome.Maps");
        assert_eq!(reference.arch, "x86_64");
        assert_eq!(reference.branch, "stable");
        let runtime = Reference::parse("runtime/org.kde.Platform/aarch64/6.10").unwrap();
        assert_eq!(runtime.kind, Kind::Runtime);
    }

    #[test]
    fn refuses_other_refs() {
        for text in [
            "",
            "org.gnome.Maps",
            "app/org.gnome.Maps",
            "app/org.gnome.Maps/x86_64",
            "app/org.gnome.Maps/x86_64/stable/more",
            "app/org.gnome.Maps//stable",
            "app/org.gnome.Maps/x86_64/",
            "app/org.gnome.Maps/x86_64/..",
            "app/../x86_64/stable",
            "app/org.gnome.Maps/x86-64/stable",
            "theme/org.gnome.Maps/x86_64/stable",
            "/app/org.gnome.Maps/x86_64/stable",
            "app/org.gnome.Maps/x86_64/sta ble",
        ] {
            assert!(Reference::parse(text).is_err(), "{text:?}");
        }
    }

    #[test]
    fn checks_ids() {
        for id in ["org.gnome.Maps", "io.github.a_b.App-2", "_a.b.c"] {
            assert!(check_id(id).is_ok(), "{id:?}");
        }
        for id in [
            "",
            "Maps",
            "gnome.Maps",
            "..",
            "...",
            "org..Maps",
            ".org.gnome.Maps",
            "org.gnome.Maps.",
            "org.gnome.2048",
            "org.gn-ome.Maps",
            "org.gnome.Maps/..",
            "../org.gnome.Maps",
            "org.gnome.Mäps",
            "org.gnome.Maps\n",
            "org.gnome.Ma\0ps",
        ] {
            assert!(check_id(id).is_err(), "{id:?}");
        }
        assert!(check_id(&format!("org.gnome.{}", "a".repeat(255))).is_err());
    }

    #[test]
    fn checks_remotes() {
        for name in ["flathub", "flathub-beta", "my.repo_2"] {
            assert!(check_remote(name).is_ok(), "{name:?}");
        }
        for name in ["", "-u", ".", "..", "file:///srv/repo", "a/b", "a b"] {
            assert!(check_remote(name).is_err(), "{name:?}");
        }
    }
}
