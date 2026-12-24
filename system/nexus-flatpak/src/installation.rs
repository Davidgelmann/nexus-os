//! Reads the Flatpak installation and changes its remotes. Everything here can
//! block and belongs on a thread of `crate::thread`.

use std::cmp::Reverse;
use std::path::{Path, PathBuf};

use libflatpak::prelude::*;
use libflatpak::{Installation, InstalledRef, Instance, RefKind, Remote, gio, glib};
use nexus_core::{Dict, Error, Result, dict};

use crate::catalogue::{Offer, Source};
use crate::error::from_glib;

pub const FLATHUB: &str = "flathub";
const FLATHUB_URL: &str = "https://dl.flathub.org/repo/";
/// The definition with Flathub's signing key. The image installs the same file.
const FLATHUB_FILE: &[u8] = include_bytes!("../../../distribution/flatpak/flathub.flatpakrepo");

/// Which installation to use.
#[derive(Clone, Debug, PartialEq)]
pub enum Location {
    /// The one for all people. Changes go through Flatpak's system helper,
    /// which asks polkit.
    System,
    /// One in a folder that this process can write to.
    Folder(PathBuf),
}

impl Location {
    pub fn open(&self) -> Result<Installation> {
        match self {
            Self::System => Installation::new_system(gio::Cancellable::NONE),
            Self::Folder(path) => {
                Installation::for_path(&gio::File::for_path(path), true, gio::Cancellable::NONE)
            }
        }
        .map_err(|error| {
            Error::NotAvailable(format!(
                "cannot open the Flatpak installation: {}",
                crate::error::message(&error)
            ))
        })
    }

    /// Known even while the installation cannot be opened.
    pub fn path(&self) -> PathBuf {
        match self {
            // libflatpak uses the same variable.
            Self::System => std::env::var_os("FLATPAK_SYSTEM_DIR")
                .map_or_else(|| PathBuf::from("/var/lib/flatpak"), PathBuf::from),
            Self::Folder(path) => path.clone(),
        }
    }
}

#[derive(Clone, Debug, PartialEq)]
pub struct RemoteInfo {
    pub name: String,
    title: String,
    url: String,
    pub enabled: bool,
    /// Its applications are meant to be listed.
    pub listed: bool,
    folder: Option<PathBuf>,
}

impl RemoteInfo {
    fn new(remote: &Remote) -> Self {
        let name = text(remote.name());
        let title = text(remote.title());
        Self {
            title: if title.is_empty() {
                name.clone()
            } else {
                title
            },
            name,
            url: text(remote.url()),
            enabled: !remote.is_disabled(),
            listed: !remote.is_noenumerate(),
            folder: remote.appstream_dir(None).and_then(|folder| folder.path()),
        }
    }

    pub fn dict(&self) -> Dict {
        dict! {
            "name" => self.name.as_str(),
            "title" => self.title.as_str(),
            "url" => self.url.as_str(),
            "enabled" => self.enabled,
        }
    }

    pub fn source(&self) -> Option<Source> {
        let folder = self
            .folder
            .clone()
            .filter(|_| self.enabled && self.listed)?;
        Some(Source {
            remote: self.name.clone(),
            folder,
        })
    }
}

#[derive(Clone, Debug, PartialEq)]
pub struct InstalledInfo {
    pub reference: String,
    pub id: String,
    pub name: String,
    pub version: String,
    pub summary: String,
    pub icon: String,
    pub remote: String,
    pub commit: String,
    pub is_app: bool,
    pub license: String,
    size: u64,
    end_of_life: String,
}

impl InstalledInfo {
    fn new(installation: &Path, installed: &InstalledRef) -> Self {
        let id = text(installed.name());
        let is_app = installed.kind() == RefKind::App;
        let name = text(installed.appdata_name());
        Self {
            reference: text(installed.format_ref()),
            name: if name.is_empty() { id.clone() } else { name },
            version: text(installed.appdata_version()),
            summary: text(installed.appdata_summary()),
            icon: if is_app {
                exported_icon(installation, &id)
            } else {
                String::new()
            },
            remote: text(installed.origin()),
            commit: text(installed.commit()),
            license: text(installed.appdata_license()),
            size: installed.installed_size(),
            end_of_life: match (installed.eol(), installed.eol_rebase()) {
                (_, Some(next)) => format!("replaced by {next}"),
                (reason, None) => text(reason),
            },
            is_app,
            id,
        }
    }

    pub fn dict(&self) -> Dict {
        dict! {
            "ref" => self.reference.as_str(),
            "id" => self.id.as_str(),
            "name" => self.name.as_str(),
            "version" => self.version.as_str(),
            "summary" => self.summary.as_str(),
            "icon" => self.icon.as_str(),
            "installedBytes" => self.size,
            "remote" => self.remote.as_str(),
            "kind" => if self.is_app { "app" } else { "runtime" },
            "endOfLife" => self.end_of_life.as_str(),
        }
    }

    /// Whether this is the application of a catalogue entry.
    pub fn is(&self, offer: &Offer) -> bool {
        self.remote == offer.remote && self.reference == offer.component.reference
    }
}

/// What the installation holds at one moment.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Snapshot {
    pub available: bool,
    pub remotes: Vec<RemoteInfo>,
    pub installed: Vec<InstalledInfo>,
}

impl Snapshot {
    pub fn read(location: &Location) -> Result<Self> {
        let installation = location.open()?;
        let mut remotes = installation
            .list_remotes(gio::Cancellable::NONE)
            .map_err(|error| from_glib(&error))?;
        // libflatpak gives those with the same priority in a random order.
        remotes.sort_by_cached_key(|remote| (Reverse(remote.prio()), remote.name()));
        let installed = installation
            .list_installed_refs(gio::Cancellable::NONE)
            .map_err(|error| from_glib(&error))?;
        let path = location.path();
        let mut installed: Vec<_> = installed
            .iter()
            .map(|installed| InstalledInfo::new(&path, installed))
            .collect();
        installed.sort_by(|a, b| a.reference.cmp(&b.reference));
        Ok(Self {
            available: true,
            remotes: remotes.iter().map(RemoteInfo::new).collect(),
            installed,
        })
    }

    pub fn installed(&self, reference: &str) -> Option<&InstalledInfo> {
        self.installed
            .iter()
            .find(|installed| installed.reference == reference)
    }

    pub fn sources(&self) -> Vec<Source> {
        self.remotes.iter().filter_map(RemoteInfo::source).collect()
    }
}

/// The largest icon that the application exports, as a path.
fn exported_icon(installation: &Path, id: &str) -> String {
    let theme = installation.join("exports/share/icons/hicolor");
    let mut found: Vec<(u32, PathBuf)> = std::fs::read_dir(theme)
        .into_iter()
        .flatten()
        .flatten()
        .filter_map(|entry| {
            let name = entry.file_name();
            let size = match name.to_str()? {
                "scalable" => u32::MAX,
                size => size.split('x').next()?.parse().ok()?,
            };
            ["svg", "png"]
                .into_iter()
                .map(|kind| entry.path().join("apps").join(format!("{id}.{kind}")))
                .find(|path| path.is_file())
                .map(|path| (size, path))
        })
        .collect();
    found.sort();
    found
        .pop()
        .map(|(_, path)| path.to_string_lossy().into_owned())
        .unwrap_or_default()
}

/// Adds Flathub, or enables it if somebody disabled it.
pub fn enable_flathub(location: &Location) -> Result<()> {
    let installation = location.open()?;
    let none = gio::Cancellable::NONE;
    let remote = match installation.remote_by_name(FLATHUB, none) {
        Ok(remote) => remote,
        Err(error) if error.matches(libflatpak::Error::RemoteNotFound) => {
            let remote = Remote::from_file(FLATHUB, &glib::Bytes::from_static(FLATHUB_FILE))
                .map_err(|error| from_glib(&error))?;
            // The file only brings the key. This demands signatures.
            remote.set_gpg_verify(true);
            return installation
                .add_remote(&remote, true, none)
                .map_err(|error| from_glib(&error));
        }
        Err(error) => return Err(from_glib(&error)),
    };
    let url = text(remote.url());
    if url.trim_end_matches('/') != FLATHUB_URL.trim_end_matches('/') {
        return Err(Error::Failed(format!(
            "the remote {FLATHUB} already exists with another address: {url}"
        )));
    }
    if remote.is_disabled() {
        remote.set_disabled(false);
        installation
            .modify_remote(&remote, none)
            .map_err(|error| from_glib(&error))?;
    }
    Ok(())
}

/// The packed AppStream data that an installed application brings along.
pub fn installed_appdata(location: &Location, installed: &InstalledInfo) -> Result<glib::Bytes> {
    let none = gio::Cancellable::NONE;
    let reference = crate::refs::Reference::parse(&installed.reference)?;
    location
        .open()?
        .installed_ref(
            RefKind::App,
            reference.id,
            Some(reference.arch),
            Some(reference.branch),
            none,
        )
        .and_then(|installed| installed.load_appdata(none))
        .map_err(|error| from_glib(&error))
}

/// Whether the application runs for this person right now.
pub fn is_running(id: &str) -> bool {
    Instance::all()
        .iter()
        .any(|instance| instance.app().as_deref() == Some(id) && instance.is_running())
}

pub fn text(value: Option<glib::GString>) -> String {
    value.map(String::from).unwrap_or_default()
}
