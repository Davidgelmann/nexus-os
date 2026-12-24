//! The applications that the remotes offer, from the AppStream data that
//! Flatpak keeps on disk.

use std::collections::HashMap;
use std::fs::File;
use std::io::{BufReader, Read};
use std::path::{Path, PathBuf};
use std::sync::Arc;
use std::time::SystemTime;

use flate2::bufread::MultiGzDecoder;
use nexus_core::{Error, Result};

use crate::appstream::{self, Component, Languages};
use crate::refs::{Kind, Reference};

/// More than ten times Flathub's size. Stops data that unpacks without end.
const MAX_UNPACKED: u64 = 1 << 30;

/// Where the data of a remote is.
#[derive(Clone, Debug, PartialEq, Eq, Hash)]
pub struct Source {
    pub remote: String,
    pub folder: PathBuf,
}

/// An application that a remote offers.
#[derive(Clone, Debug)]
pub struct Offer {
    pub remote: String,
    pub id: String,
    pub branch: String,
    pub folder: PathBuf,
    pub component: Component,
    /// Lower case copies for the search.
    id_key: String,
    names: Vec<String>,
    summaries: Vec<String>,
    keywords: Vec<String>,
}

impl Offer {
    fn new(source: &Source, component: Component) -> Option<Self> {
        // The remote controls this text, so it is checked like a client's.
        let (id, branch) = {
            let reference = Reference::parse(&component.reference).ok()?;
            if reference.kind != Kind::App {
                return None;
            }
            (reference.id.to_owned(), reference.branch.to_owned())
        };
        Some(Self {
            remote: source.remote.clone(),
            id_key: id.to_lowercase(),
            names: lower(&component.names),
            summaries: lower(&component.summaries),
            keywords: lower(&component.keywords),
            id,
            branch,
            folder: source.folder.clone(),
            component,
        })
    }

    /// The path of the largest cached icon, or nothing.
    pub fn icon(&self) -> String {
        let mut icons: Vec<_> = self.component.icons.iter().collect();
        icons.sort_by_key(|(size, _)| std::cmp::Reverse(*size));
        icons
            .into_iter()
            .map(|(size, name)| {
                self.folder
                    .join("icons")
                    .join(format!("{size}x{size}"))
                    .join(name)
            })
            .find(|path| path.is_file())
            .map(|path| path.to_string_lossy().into_owned())
            .unwrap_or_default()
    }

    /// How well the words match. `None` unless each word is found somewhere.
    fn score(&self, words: &[String], phrase: &str) -> Option<u32> {
        let mut score = 0;
        for word in words {
            score += self.score_word(word)?;
        }
        if self.names.iter().any(|name| name == phrase) || self.id_key == phrase {
            score += 1000;
        } else if self.names.iter().any(|name| name.starts_with(phrase)) {
            score += 500;
        }
        Some(score)
    }

    fn score_word(&self, word: &str) -> Option<u32> {
        let best = |texts: &[String], whole, start, inside| {
            texts
                .iter()
                .filter_map(|text| match_word(text, word, whole, start, inside))
                .max()
        };
        let id_end = self.id_key.rsplit('.').next().unwrap_or_default();
        [
            best(&self.names, 100, 80, 60),
            match_word(id_end, word, 50, 40, 20),
            // The rest of an ID says little: "org" is in most of them.
            self.id_key.contains(word).then_some(1),
            best(&self.keywords, 35, 25, 10),
            best(&self.summaries, 15, 10, 5),
        ]
        .into_iter()
        .flatten()
        .max()
    }
}

fn lower(texts: &[String]) -> Vec<String> {
    texts.iter().map(|text| text.to_lowercase()).collect()
}

/// Rates a whole word, the start of one, or a match inside one.
fn match_word(text: &str, word: &str, whole: u32, start: u32, inside: u32) -> Option<u32> {
    let mut best = text.contains(word).then_some(inside)?;
    for part in text.split(|character: char| !character.is_alphanumeric()) {
        if part == word {
            return Some(whole);
        }
        if part.starts_with(word) {
            best = start;
        }
    }
    Some(best)
}

/// Tells when a file has other content. The path counts too: Flatpak puts each
/// version in a new folder, and all files in there can have the time 0.
#[derive(Clone, Debug, PartialEq)]
struct Stamp {
    path: PathBuf,
    modified: Option<SystemTime>,
    size: u64,
}

impl Stamp {
    fn of(path: &Path) -> Option<Self> {
        let path = path.canonicalize().ok()?;
        let metadata = path.metadata().ok()?;
        Some(Self {
            path,
            modified: metadata.modified().ok(),
            size: metadata.len(),
        })
    }
}

#[derive(Debug)]
struct Cached {
    stamp: Stamp,
    offers: Arc<Vec<Offer>>,
}

/// Keeps parsed data until the files change.
#[derive(Debug)]
pub struct Catalogue {
    languages: Languages,
    cache: HashMap<Source, Cached>,
}

impl Catalogue {
    pub fn new(languages: Languages) -> Self {
        Self {
            languages,
            cache: HashMap::new(),
        }
    }

    /// The offers of all sources, in their order. Reads what is new or changed.
    pub fn offers(&mut self, sources: &[Source]) -> Vec<Arc<Vec<Offer>>> {
        self.cache.retain(|source, _| sources.contains(source));
        sources
            .iter()
            .filter_map(|source| self.load(source))
            .collect()
    }

    fn load(&mut self, source: &Source) -> Option<Arc<Vec<Offer>>> {
        let file = ["appstream.xml.gz", "appstream.xml"]
            .into_iter()
            .map(|name| source.folder.join(name))
            .find_map(|path| Stamp::of(&path));
        let Some(stamp) = file else {
            // Nothing fetched yet, or the remote has no such data.
            self.cache.remove(source);
            return None;
        };
        if let Some(cached) = self.cache.get(source)
            && cached.stamp == stamp
        {
            return Some(cached.offers.clone());
        }
        let offers = match read(&stamp.path, &self.languages) {
            Ok(components) => components
                .into_iter()
                .filter_map(|component| Offer::new(source, component))
                .collect(),
            Err(error) => {
                tracing::warn!(remote = source.remote, %error, "cannot read the catalogue");
                Vec::new()
            }
        };
        let offers = Arc::new(offers);
        // A broken file is remembered too, so that it is reported once.
        self.cache.insert(
            source.clone(),
            Cached {
                stamp,
                offers: offers.clone(),
            },
        );
        Some(offers)
    }
}

fn read(path: &Path, languages: &Languages) -> Result<Vec<Component>> {
    let file = BufReader::new(File::open(path)?);
    if path.extension().is_some_and(|extension| extension == "gz") {
        parse_packed(file, languages)
    } else {
        appstream::parse(BufReader::new(file.take(MAX_UNPACKED)), languages)
    }
}

/// Reads gzip-compressed AppStream data.
pub fn parse_packed(input: impl std::io::BufRead, languages: &Languages) -> Result<Vec<Component>> {
    let unpacked = MultiGzDecoder::new(input).take(MAX_UNPACKED);
    appstream::parse(BufReader::with_capacity(1 << 16, unpacked), languages)
}

/// The best matches first. An empty text gives all applications by name.
pub fn search<'a>(offers: &'a [Arc<Vec<Offer>>], text: &str, limit: usize) -> Vec<&'a Offer> {
    let phrase = text.trim().to_lowercase();
    let words: Vec<String> = phrase.split_whitespace().map(str::to_owned).collect();
    let mut matches: Vec<(u32, &Offer)> = offers
        .iter()
        .flat_map(|offers| offers.iter())
        .filter_map(|offer| {
            let score = if words.is_empty() {
                0
            } else {
                offer.score(&words, &phrase)?
            };
            Some((score, offer))
        })
        .collect();
    // The sort keeps the order of the remotes for equal applications.
    matches.sort_by(|(a_score, a), (b_score, b)| {
        b_score
            .cmp(a_score)
            .then_with(|| sort_name(a).cmp(&sort_name(b)))
            .then_with(|| a.id.cmp(&b.id))
    });
    matches
        .into_iter()
        .take(limit)
        .map(|(_, offer)| offer)
        .collect()
}

fn sort_name(offer: &Offer) -> String {
    offer.component.name.to_lowercase()
}

/// The offer to show for an ID: the installed one, then a stable one, then the
/// first.
pub fn find<'a>(
    offers: &'a [Arc<Vec<Offer>>],
    id: &str,
    installed: impl Fn(&Offer) -> bool,
) -> Result<&'a Offer> {
    let matches: Vec<&Offer> = offers
        .iter()
        .flat_map(|offers| offers.iter())
        .filter(|offer| offer.id == id)
        .collect();
    matches
        .iter()
        .find(|offer| installed(offer))
        .or_else(|| matches.iter().find(|offer| offer.branch == "stable"))
        .or_else(|| matches.first())
        .copied()
        .ok_or_else(|| Error::NotFound(format!("no catalogue has {id}")))
}

#[cfg(test)]
mod tests {
    use std::io::Write;

    use flate2::Compression;
    use flate2::write::GzEncoder;

    use super::*;

    fn component(id: &str, name: &str, summary: &str, keywords: &str) -> String {
        format!(
            "<component><id>{id}</id><name>{name}</name><summary>{summary}</summary>\
             <keywords><keyword>{keywords}</keyword></keywords>\
             <icon type=\"cached\" width=\"64\">{id}.png</icon>\
             <icon type=\"cached\" width=\"128\">{id}.png</icon>\
             <bundle type=\"flatpak\">app/{id}/x86_64/stable</bundle></component>"
        )
    }

    fn write(folder: &Path, components: &str) {
        let mut file = GzEncoder::new(
            File::create(folder.join("appstream.xml.gz")).unwrap(),
            Compression::fast(),
        );
        write!(file, "<components>{components}</components>").unwrap();
        file.finish().unwrap();
    }

    fn source(folder: &Path) -> Source {
        Source {
            remote: "test".into(),
            folder: folder.to_owned(),
        }
    }

    fn ids(offers: &[Arc<Vec<Offer>>], text: &str) -> Vec<String> {
        search(offers, text, 10)
            .into_iter()
            .map(|offer| offer.id.clone())
            .collect()
    }

    #[test]
    fn ranks_name_id_keywords_and_summary() {
        let folder = tempfile::tempdir().unwrap();
        let all = [
            component("org.a.Summary", "Alpha", "A map of the world", "x"),
            component("org.b.Keyword", "Beta", "Nothing", "map"),
            component("org.c.Map", "Gamma", "Nothing", "x"),
            component("org.d.Inside", "Bitmap", "Nothing", "x"),
            component("org.e.Start", "Maps", "Nothing", "x"),
            component("org.f.Exact", "Map", "Nothing", "x"),
            component("org.g.Other", "Zeta", "Nothing", "x"),
        ];
        write(folder.path(), &all.concat());
        let mut catalogue = Catalogue::new(Languages::default());
        let offers = catalogue.offers(&[source(folder.path())]);
        assert_eq!(
            ids(&offers, " MAP "),
            [
                "org.f.Exact",
                "org.e.Start",
                "org.d.Inside",
                "org.c.Map",
                "org.b.Keyword",
                "org.a.Summary"
            ]
        );
        assert_eq!(ids(&offers, "map world"), ["org.a.Summary"]);
        assert_eq!(ids(&offers, "org.c.Map"), ["org.c.Map"]);
        assert!(ids(&offers, "map nowhere").is_empty());
        assert_eq!(ids(&offers, "")[..2], ["org.a.Summary", "org.b.Keyword"]);
        assert_eq!(search(&offers, "map", 2).len(), 2);
        assert!(search(&offers, "map", 0).is_empty());
    }

    #[test]
    fn reads_again_after_a_change() {
        let folder = tempfile::tempdir().unwrap();
        let sources = [source(folder.path())];
        let mut catalogue = Catalogue::new(Languages::default());
        assert!(catalogue.offers(&sources).is_empty());

        write(folder.path(), &component("org.a.One", "One", "", ""));
        let first = catalogue.offers(&sources);
        assert_eq!(ids(&first, ""), ["org.a.One"]);
        let again = catalogue.offers(&sources);
        assert!(Arc::ptr_eq(&first[0], &again[0]), "parsed twice");

        let more = [
            component("org.a.One", "One", "", ""),
            component("org.b.Two", "Two", "", ""),
        ];
        write(folder.path(), &more.concat());
        assert_eq!(
            ids(&catalogue.offers(&sources), ""),
            ["org.a.One", "org.b.Two"]
        );
        assert!(catalogue.offers(&[]).is_empty());
        assert!(catalogue.cache.is_empty());
    }

    #[test]
    fn follows_the_active_link() {
        // Flatpak switches a link, and OSTree sets all file times to 0.
        let folder = tempfile::tempdir().unwrap();
        let link = folder.path().join("active");
        let mut catalogue = Catalogue::new(Languages::default());
        for (version, name) in [("one", "org.a.One"), ("two", "org.a.Two")] {
            let version = folder.path().join(version);
            std::fs::create_dir(&version).unwrap();
            write(&version, &component(name, "Same", "", ""));
            File::options()
                .write(true)
                .open(version.join("appstream.xml.gz"))
                .unwrap()
                .set_modified(SystemTime::UNIX_EPOCH)
                .unwrap();
            let _ = std::fs::remove_file(&link);
            std::os::unix::fs::symlink(&version, &link).unwrap();
            assert_eq!(ids(&catalogue.offers(&[source(&link)]), ""), [name]);
        }
    }

    #[test]
    fn leaves_out_what_is_no_application() {
        let folder = tempfile::tempdir().unwrap();
        let odd = "<component><name>A</name></component>\
            <component><name>B</name><bundle type=\"flatpak\">runtime/org.a.B/x86_64/1</bundle></component>\
            <component><name>C</name><bundle type=\"flatpak\">app/../x86_64/1</bundle></component>";
        write(folder.path(), odd);
        let mut catalogue = Catalogue::new(Languages::default());
        assert!(ids(&catalogue.offers(&[source(folder.path())]), "").is_empty());
    }

    #[test]
    fn a_broken_file_gives_nothing() {
        let folder = tempfile::tempdir().unwrap();
        std::fs::write(folder.path().join("appstream.xml.gz"), "no gzip").unwrap();
        let mut catalogue = Catalogue::new(Languages::default());
        assert!(ids(&catalogue.offers(&[source(folder.path())]), "").is_empty());
    }

    #[test]
    fn finds_the_largest_icon_that_exists() {
        let folder = tempfile::tempdir().unwrap();
        write(folder.path(), &component("org.a.One", "One", "", ""));
        let mut catalogue = Catalogue::new(Languages::default());
        let offers = catalogue.offers(&[source(folder.path())]);
        let offer = find(&offers, "org.a.One", |_| false).unwrap();
        assert_eq!(offer.icon(), "");
        let small = folder.path().join("icons/64x64");
        std::fs::create_dir_all(&small).unwrap();
        std::fs::write(small.join("org.a.One.png"), "").unwrap();
        assert_eq!(
            offer.icon(),
            small.join("org.a.One.png").to_string_lossy().into_owned()
        );
        assert!(matches!(
            find(&offers, "org.a.Two", |_| false),
            Err(Error::NotFound(_))
        ));
    }
}
