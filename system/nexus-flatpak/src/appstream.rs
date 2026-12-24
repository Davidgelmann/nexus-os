//! Reads AppStream catalogue data as a stream. Flathub's is about 50 MB of XML
//! with all translations, so only the wanted language is kept.

use std::io::BufRead;

use nexus_core::{Error, Result};
use quick_xml::Reader;
use quick_xml::escape::resolve_predefined_entity;
use quick_xml::events::{BytesRef, BytesStart, Event};

/// Languages in order of preference. English is the language of texts without
/// `xml:lang` and always the last resort.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Languages(Vec<String>);

impl Languages {
    /// Takes names such as `de_DE.UTF-8`, `de` and `C`.
    pub fn new<T: AsRef<str>>(names: impl IntoIterator<Item = T>) -> Self {
        let mut languages = Vec::new();
        for name in names {
            let name = normalise(name.as_ref());
            if matches!(name.as_str(), "c" | "posix" | "en") {
                break;
            }
            if !name.is_empty() && !languages.contains(&name) {
                languages.push(name);
            }
        }
        Self(languages)
    }

    fn untranslated(&self) -> usize {
        self.0.len()
    }

    /// The lower, the better. `None` when the person does not read it.
    fn rank(&self, language: &str) -> Option<usize> {
        let language = normalise(language);
        if let Some(rank) = self.0.iter().position(|wanted| *wanted == language) {
            return Some(rank);
        }
        matches!(language.as_str(), "c" | "en").then(|| self.untranslated())
    }
}

/// AppStream files use both `pt-BR` and `pt_BR`.
fn normalise(language: &str) -> String {
    let language = language.trim().to_lowercase().replace('-', "_");
    let (name, modifier) = match language.split_once('@') {
        Some((name, modifier)) => (name, Some(modifier)),
        None => (language.as_str(), None),
    };
    let name = name.split('.').next().unwrap_or_default();
    match modifier {
        Some(modifier) => format!("{name}@{modifier}"),
        None => name.to_owned(),
    }
}

/// What NEXUS uses of a component.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Component {
    /// The Flatpak ref, empty if the component does not name one.
    pub reference: String,
    pub name: String,
    pub summary: String,
    /// Plain text: a blank line between paragraphs, a bullet before list items.
    pub description: String,
    pub developer: String,
    pub license: String,
    pub homepage: String,
    /// The default one comes first.
    pub screenshots: Vec<String>,
    pub version: String,
    /// File names of cached icons with their sizes.
    pub icons: Vec<(u32, String)>,
    /// All names, summaries and keywords in the wanted languages and English.
    pub names: Vec<String>,
    pub summaries: Vec<String>,
    pub keywords: Vec<String>,
}

/// A text of which only the best translation counts.
#[derive(Debug, Default)]
struct Translated(Option<(usize, String)>);

impl Translated {
    fn offer(&mut self, rank: usize, text: &str) {
        if !text.is_empty() && self.0.as_ref().is_none_or(|(best, _)| rank < *best) {
            self.0 = Some((rank, text.to_owned()));
        }
    }

    fn take(self) -> String {
        self.0.map(|(_, text)| text).unwrap_or_default()
    }
}

#[derive(Debug, Default)]
struct Builder {
    component: Component,
    name: Translated,
    summary: Translated,
    developer: Translated,
    /// One text for each language rank.
    descriptions: Vec<String>,
    default_screenshot: bool,
    /// The best image of the current screenshot: is it the source, width, URL.
    image: Option<(bool, u32, String)>,
}

impl Builder {
    fn describe(&mut self, rank: usize, prefix: &str, text: &str) {
        if text.is_empty() {
            return;
        }
        if self.descriptions.len() <= rank {
            self.descriptions.resize(rank + 1, String::new());
        }
        let description = &mut self.descriptions[rank];
        if !description.is_empty() {
            let after_item = continues_list(description, prefix);
            description.push_str(if after_item { "\n" } else { "\n\n" });
        }
        description.push_str(prefix);
        description.push_str(text);
    }

    fn finish(self) -> Component {
        let mut component = self.component;
        component.name = self.name.take();
        component.summary = self.summary.take();
        component.developer = self.developer.take();
        component.description = self
            .descriptions
            .into_iter()
            .find(|text| !text.is_empty())
            .unwrap_or_default();
        component
    }
}

/// Whether the last line is an item of the same list.
fn continues_list(description: &str, prefix: &str) -> bool {
    let last = description.rsplit('\n').next().unwrap_or_default();
    if prefix == BULLET {
        return last.starts_with(BULLET);
    }
    // The number before this one.
    let number = |text: &str| {
        text.split_once(". ")
            .and_then(|(n, _)| n.parse::<u32>().ok())
    };
    number(prefix).is_some_and(|current| current > 1 && number(last) == Some(current - 1))
}

const BULLET: &str = "• ";

/// An open element below `component`.
struct Element {
    name: String,
    /// The rank of its language, `None` if nobody wants it.
    rank: Option<usize>,
    /// `type` and `width`, where they matter.
    kind: String,
    width: u32,
    /// Items seen in an ordered list, for each language rank.
    items: Vec<u32>,
}

/// Reads all components of a catalogue. Fails on broken XML, because half a
/// catalogue would look like removed applications.
pub fn parse(input: impl BufRead, languages: &Languages) -> Result<Vec<Component>> {
    let mut reader = Reader::from_reader(input);
    let mut buffer = Vec::new();
    let mut components = Vec::new();
    let mut builder: Option<Builder> = None;
    let mut path: Vec<Element> = Vec::new();
    let mut text = String::new();
    let mut depth = 0_usize;
    loop {
        buffer.clear();
        match reader.read_event_into(&mut buffer).map_err(broken)? {
            Event::Start(start) => {
                depth += 1;
                let Some(builder) = &mut builder else {
                    if start.local_name().as_ref() == b"component" {
                        builder = Some(Builder::default());
                        path.clear();
                    }
                    continue;
                };
                let inherited = path
                    .last()
                    .map_or(Some(languages.untranslated()), |parent| parent.rank);
                let element = open(&start, inherited, languages)?;
                begin(builder, &path, &element, &start)?;
                if !matches!(element.name.as_str(), "em" | "code") {
                    text.clear();
                }
                path.push(element);
            }
            Event::Empty(start) => {
                if let Some(builder) = &mut builder {
                    let element = open(&start, None, languages)?;
                    begin(builder, &path, &element, &start)?;
                }
            }
            Event::End(_) => {
                depth = depth.saturating_sub(1);
                let Some(element) = path.pop() else {
                    // Either the component itself or something around it.
                    if let Some(builder) = builder.take() {
                        components.push(builder.finish());
                    }
                    continue;
                };
                if let Some(builder) = &mut builder {
                    end(builder, &mut path, &element, &mut text);
                }
            }
            Event::Text(part) if builder.is_some() => {
                text.push_str(&part.decode().map_err(broken)?);
            }
            Event::CData(part) if builder.is_some() => {
                text.push_str(&part.decode().map_err(broken)?);
            }
            Event::GeneralRef(reference) if builder.is_some() => {
                push_reference(&mut text, &reference)?;
            }
            Event::Eof => break,
            _ => {}
        }
    }
    if depth > 0 {
        return Err(broken("the file is incomplete"));
    }
    Ok(components)
}

fn broken(error: impl std::fmt::Display) -> Error {
    Error::Failed(format!("broken AppStream data: {error}"))
}

fn push_reference(text: &mut String, reference: &BytesRef<'_>) -> Result<()> {
    if let Some(character) = reference.resolve_char_ref().map_err(broken)? {
        text.push(character);
        return Ok(());
    }
    let name = reference.decode().map_err(broken)?;
    // Unknown entities would need a DTD. They are left out.
    text.push_str(resolve_predefined_entity(&name).unwrap_or_default());
    Ok(())
}

fn attribute(start: &BytesStart<'_>, name: &str) -> Result<Option<String>> {
    let Some(attribute) = start.try_get_attribute(name).map_err(broken)? else {
        return Ok(None);
    };
    let value = attribute
        .decode_and_unescape_value(start.decoder())
        .map_err(broken)?;
    Ok(Some(value.into_owned()))
}

fn open(
    start: &BytesStart<'_>,
    inherited: Option<usize>,
    languages: &Languages,
) -> Result<Element> {
    let rank = match attribute(start, "xml:lang")? {
        Some(language) => languages.rank(&language),
        None => inherited,
    };
    let name = String::from_utf8_lossy(start.local_name().as_ref()).into_owned();
    let (mut kind, mut width) = (String::new(), 0);
    if matches!(name.as_str(), "icon" | "image" | "url" | "bundle") {
        kind = attribute(start, "type")?.unwrap_or_default();
        width = attribute(start, "width")?
            .and_then(|width| width.parse().ok())
            .unwrap_or(0);
    }
    Ok(Element {
        name,
        rank,
        kind,
        width,
        items: Vec::new(),
    })
}

/// Handles elements whose attributes matter.
fn begin(
    builder: &mut Builder,
    path: &[Element],
    element: &Element,
    start: &BytesStart<'_>,
) -> Result<()> {
    let parents: Vec<&str> = path.iter().map(|parent| parent.name.as_str()).collect();
    match (parents.as_slice(), element.name.as_str()) {
        // The newest release is the first.
        (["releases"], "release") if builder.component.version.is_empty() => {
            builder.component.version = attribute(start, "version")?.unwrap_or_default();
        }
        (["screenshots"], "screenshot") => {
            builder.default_screenshot = attribute(start, "type")?.as_deref() == Some("default");
            builder.image = None;
        }
        _ => {}
    }
    Ok(())
}

fn end(builder: &mut Builder, path: &mut [Element], element: &Element, text: &mut String) {
    let in_description = path
        .first()
        .is_some_and(|parent| parent.name == "description");
    if in_description && matches!(element.name.as_str(), "em" | "code") {
        // Part of the sentence around it.
        return;
    }
    let content = collapse(text);
    text.clear();
    if in_description {
        if let Some(rank) = element.rank {
            match element.name.as_str() {
                "p" => builder.describe(rank, "", &content),
                "li" => {
                    let prefix = item_prefix(path.last_mut(), rank);
                    builder.describe(rank, &prefix, &content);
                }
                _ => {}
            }
        }
        return;
    }
    let parents: Vec<&str> = path.iter().map(|parent| parent.name.as_str()).collect();
    let component = &mut builder.component;
    match (parents.as_slice(), element.name.as_str()) {
        ([], "name") => {
            if let Some(rank) = element.rank {
                builder.name.offer(rank, &content);
                add(&mut component.names, content);
            }
        }
        ([], "summary") => {
            if let Some(rank) = element.rank {
                builder.summary.offer(rank, &content);
                add(&mut component.summaries, content);
            }
        }
        (["keywords"], "keyword") if element.rank.is_some() => {
            add(&mut component.keywords, content);
        }
        ([], "developer_name") | (["developer"], "name") => {
            if let Some(rank) = element.rank {
                builder.developer.offer(rank, &content);
            }
        }
        ([], "project_license") => component.license = content,
        ([], "url") if element.kind == "homepage" && is_web_address(&content) => {
            component.homepage = content;
        }
        ([], "bundle") if element.kind == "flatpak" => component.reference = content,
        ([], "icon") if element.kind == "cached" && is_file_name(&content) => {
            component.icons.push((element.width, content));
        }
        (["screenshots", "screenshot"], "image")
            if element.rank.is_some() && is_web_address(&content) =>
        {
            let image = (element.kind != "thumbnail", element.width, content);
            if builder
                .image
                .as_ref()
                .is_none_or(|best| (image.0, image.1) > (best.0, best.1))
            {
                builder.image = Some(image);
            }
        }
        (["screenshots"], "screenshot") => {
            if let Some((_, _, address)) = builder.image.take() {
                let position = if builder.default_screenshot {
                    0
                } else {
                    component.screenshots.len()
                };
                component.screenshots.insert(position, address);
            }
        }
        _ => {}
    }
}

/// The number or bullet in front of a list item.
fn item_prefix(list: Option<&mut Element>, rank: usize) -> String {
    let Some(list) = list.filter(|list| list.name == "ol") else {
        return BULLET.to_owned();
    };
    if list.items.len() <= rank {
        list.items.resize(rank + 1, 0);
    }
    list.items[rank] += 1;
    format!("{}. ", list.items[rank])
}

fn add(list: &mut Vec<String>, text: String) {
    if !text.is_empty() && !list.contains(&text) {
        list.push(text);
    }
}

fn collapse(text: &str) -> String {
    text.split_whitespace().collect::<Vec<_>>().join(" ")
}

/// Only addresses that a browser may open. The data comes from strangers.
fn is_web_address(address: &str) -> bool {
    ["https://", "http://"]
        .iter()
        .any(|scheme| address.len() > scheme.len() && address.starts_with(scheme))
}

fn is_file_name(name: &str) -> bool {
    !name.is_empty() && !name.starts_with('.') && !name.contains(['/', '\0'])
}

#[cfg(test)]
mod tests;
