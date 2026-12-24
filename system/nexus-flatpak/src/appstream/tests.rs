use super::*;

const CATALOGUE: &str = r#"<?xml version="1.0" encoding="UTF-8"?>
<components version="0.16" origin="flatpak">
  <component type="desktop-application">
    <id>org.example.Maps.desktop</id>
    <name>Maps &amp; More</name>
    <name xml:lang="de">Karten &#38; mehr</name>
    <name xml:lang="fr">Cartes</name>
    <summary>Find places</summary>
    <summary xml:lang="de-DE">Orte finden</summary>
    <description>
      <p>Shows   <em>maps</em>
         of <code>anything</code>.</p>
      <p>It can:</p>
      <ul><li>zoom</li><li>pan &lt;fast&gt;</li></ul>
      <ol><li>Open</li><li>Look</li></ol>
      <p>End.</p>
    </description>
    <description xml:lang="de"><p>Zeigt Karten.</p></description>
    <developer id="org.example"><name>Example Team</name></developer>
    <project_license>GPL-3.0-or-later</project_license>
    <url type="bugtracker">https://example.org/bugs</url>
    <url type="homepage">https://example.org</url>
    <keywords><keyword>atlas</keyword></keywords>
    <keywords xml:lang="de"><keyword>Landkarte</keyword></keywords>
    <keywords xml:lang="fr"><keyword>carte</keyword></keywords>
    <screenshots>
      <screenshot>
        <caption>Second</caption>
        <image type="thumbnail" width="1504">https://example.org/2-small.png</image>
        <image type="source" width="800">https://example.org/2.png</image>
      </screenshot>
      <screenshot type="default">
        <image type="source" width="800">https://example.org/1.png</image>
      </screenshot>
      <screenshot><image type="source">file:///etc/passwd</image></screenshot>
    </screenshots>
    <icon type="cached" height="64" width="64">org.example.Maps.png</icon>
    <icon type="cached" height="128" width="128">org.example.Maps.png</icon>
    <icon type="cached" width="256">../../secret.png</icon>
    <icon type="remote" width="512">https://example.org/icon.png</icon>
    <releases>
      <release version="2.1" timestamp="2"><description><p>News</p></description></release>
      <release version="2.0" timestamp="1"/>
    </releases>
    <provides><id>org.example.Old.desktop</id></provides>
    <custom><name>not this name</name></custom>
    <bundle type="flatpak" runtime="a" sdk="b">app/org.example.Maps/x86_64/stable</bundle>
  </component>
  <component type="runtime">
    <id>org.example.Platform</id>
    <name>Platform</name>
    <releases><release version="1"/></releases>
    <bundle type="flatpak">runtime/org.example.Platform/x86_64/1</bundle>
  </component>
</components>
"#;

fn read(languages: &[&str]) -> Vec<Component> {
    parse(CATALOGUE.as_bytes(), &Languages::new(languages)).unwrap()
}

#[test]
fn reads_english_by_default() {
    let components = read(&["C"]);
    assert_eq!(components.len(), 2);
    let maps = &components[0];
    assert_eq!(maps.reference, "app/org.example.Maps/x86_64/stable");
    assert_eq!(maps.name, "Maps & More");
    assert_eq!(maps.summary, "Find places");
    assert_eq!(maps.developer, "Example Team");
    assert_eq!(maps.license, "GPL-3.0-or-later");
    assert_eq!(maps.homepage, "https://example.org");
    assert_eq!(maps.version, "2.1");
    assert_eq!(maps.keywords, ["atlas"]);
    assert_eq!(
        maps.screenshots,
        ["https://example.org/1.png", "https://example.org/2.png"]
    );
    assert_eq!(
        maps.icons,
        [
            (64, "org.example.Maps.png".to_owned()),
            (128, "org.example.Maps.png".to_owned())
        ]
    );
    assert_eq!(components[1].name, "Platform");
    assert_eq!(components[1].version, "1");
}

#[test]
fn descriptions_become_plain_text() {
    assert_eq!(
        read(&["en_US.UTF-8", "en_US", "en", "C"])[0].description,
        "Shows maps of anything.\n\nIt can:\n\n• zoom\n• pan <fast>\n\n1. Open\n2. Look\n\nEnd."
    );
}

#[test]
fn prefers_the_language_of_the_person() {
    let maps = &read(&["de_DE.UTF-8", "de_DE", "de", "C"])[0];
    assert_eq!(maps.name, "Karten & mehr");
    assert_eq!(maps.summary, "Orte finden");
    assert_eq!(maps.description, "Zeigt Karten.");
    assert_eq!(maps.names, ["Maps & More", "Karten & mehr"]);
    assert_eq!(maps.keywords, ["atlas", "Landkarte"]);
}

#[test]
fn falls_back_to_english() {
    let maps = &read(&["pl_PL.UTF-8", "pl", "C"])[0];
    assert_eq!(maps.name, "Maps & More");
    // French has a name but no summary.
    let maps = &read(&["fr", "C"])[0];
    assert_eq!(maps.name, "Cartes");
    assert_eq!(maps.summary, "Find places");
    // English comes before German for this person.
    assert_eq!(read(&["en_GB", "en", "de"])[0].name, "Maps & More");
}

#[test]
fn paragraphs_can_carry_their_own_language() {
    let xml = r#"<component><name>A</name><description>
        <p>Text</p><p xml:lang="de">Text auf Deutsch</p>
        <ol><li>One</li><li xml:lang="de">Eins</li><li xml:lang="fr">Un</li></ol>
        </description></component>"#;
    let german = parse(xml.as_bytes(), &Languages::new(["de"])).unwrap();
    assert_eq!(german[0].description, "Text auf Deutsch\n\n1. Eins");
    let english = parse(xml.as_bytes(), &Languages::default()).unwrap();
    assert_eq!(english[0].description, "Text\n\n1. One");
}

#[test]
fn normalises_language_names() {
    assert_eq!(normalise("pt-BR"), "pt_br");
    assert_eq!(normalise("de_DE.UTF-8"), "de_de");
    assert_eq!(normalise("sr_RS.UTF-8@latin"), "sr_rs@latin");
}

#[test]
fn broken_data_is_an_error() {
    for xml in [
        "<components><component><name>A</name>",
        "<components><component><name>A</summary></component></components>",
        "<components><component><name>A</name></component",
    ] {
        assert!(
            parse(xml.as_bytes(), &Languages::default()).is_err(),
            "{xml}"
        );
    }
    let nothing = parse("<components/>".as_bytes(), &Languages::default()).unwrap();
    assert!(nothing.is_empty());
}
