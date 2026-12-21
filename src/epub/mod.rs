//! Reflowable EPUB 3.3. All hrefs are generated ASCII names in one directory.
mod css;
mod stage;
mod xhtml;
use crate::{
    Diagnostic,
    compiler::{Front, ResolvedDocument},
    project::{Project, Result},
};
pub use stage::Stage;
use std::{collections::BTreeMap, fmt::Write};
use xhtml::{Renderer, page, plate};

fn escape(text: &str) -> String {
    let mut s = String::with_capacity(text.len());
    for c in text.chars() {
        match c {
            '&' => s.push_str("&amp;"),
            '<' => s.push_str("&lt;"),
            '>' => s.push_str("&gt;"),
            '"' => s.push_str("&quot;"),
            '\r' => s.push_str("&#13;"),
            '\n' => s.push_str("&#10;"),
            '\t' => s.push_str("&#9;"),
            _ => s.push(c),
        }
    }
    s
}

const CONTAINER: &str = r#"<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles><rootfile full-path="EPUB/package.opf" media-type="application/oebps-package+xml"/></rootfiles></container>"#;

fn metadata(doc: &ResolvedDocument) -> Result<String> {
    let b = &doc.book;
    let id = if let Some(isbn) = &doc.profile.publication.isbn {
        format!("urn:isbn:{isbn}")
    } else {
        let mut h = stage::digest(&[&b.title, &b.subtitle, &b.author, &b.language, &b.edition])?;
        // UUIDv8 with RFC variant bits and a SHA-256 derived payload.
        let variant = 8 + (h.as_bytes()[16] as char).to_digit(16).unwrap() % 4;
        h.replace_range(12..13, "8");
        h.replace_range(16..17, &format!("{variant:x}"));
        format!(
            "urn:uuid:{}-{}-{}-{}-{}",
            &h[..8],
            &h[8..12],
            &h[12..16],
            &h[16..20],
            &h[20..32]
        )
    };
    let mut xml = format!(r#"<dc:identifier id="uid">{id}</dc:identifier>"#);
    for (name, value) in [
        ("title", &b.title),
        ("creator", &b.author),
        ("language", &b.language),
        ("publisher", &b.publisher),
        ("rights", &b.copyright),
    ] {
        if !value.is_empty() {
            write!(xml, "<dc:{name}>{}</dc:{name}>", escape(value)).unwrap()
        }
    }
    if !b.subtitle.is_empty() {
        write!(xml,r##"<dc:title id="sub">{}</dc:title><meta refines="#sub" property="title-type">subtitle</meta>"##,escape(&b.subtitle)).unwrap();
    }
    if let Some(date) = b.publication_date {
        write!(xml, "<dc:date>{date}</dc:date>").unwrap()
    }
    let date = b
        .publication_date
        .map(|d| d.to_string())
        .unwrap_or_else(|| "2000-01-01".into());
    write!(
        xml,
        r#"<meta property="dcterms:modified">{date}T00:00:00Z</meta>"#
    )
    .unwrap();
    Ok(xml)
}

#[derive(Default)]
struct Package {
    files: BTreeMap<String, Vec<u8>>,
    manifest: String,
    spine: String,
}

impl Package {
    fn add(
        &mut self,
        href: &str,
        mime: &str,
        data: impl Into<Vec<u8>>,
        property: &str,
        spine: bool,
    ) {
        let id = self.files.len();
        write!(
            self.manifest,
            r#"<item id="r{id}" href="{href}" media-type="{mime}""#
        )
        .unwrap();
        if !property.is_empty() {
            write!(self.manifest, r#" properties="{property}""#).unwrap()
        }
        self.manifest.push_str("/>");
        if spine {
            write!(self.spine, r#"<itemref idref="r{id}"/>"#).unwrap()
        }
        self.files.insert(format!("EPUB/{href}"), data.into());
    }
    fn content(&mut self, lang: &str, title: &str, body: &str) -> String {
        let name = format!("page-{}.xhtml", self.files.len());
        self.add(
            &name,
            "application/xhtml+xml",
            page(lang, title, body),
            "",
            true,
        );
        name
    }

    fn render(project: &Project, doc: &ResolvedDocument) -> Result<(Self, Vec<Diagnostic>)> {
        let mut pkg = Self::default();
        let mut assets = BTreeMap::new();
        for (i, path) in doc.assets.iter().enumerate() {
            let bytes = project.root.bytes(path)?;
            let (ext, mime) = if path.starts_with("assets/fonts/") {
                if bytes.starts_with(b"OTTO") {
                    ("otf", "font/otf")
                } else {
                    ("ttf", "font/ttf")
                }
            } else if bytes.starts_with(b"\x89PNG") {
                ("png", "image/png")
            } else {
                ("jpg", "image/jpeg")
            };
            let url = format!("asset-{i}.{ext}");
            let cover = doc
                .front
                .iter()
                .any(|f| matches!(f,Front::Cover(p) if p==path));
            pkg.add(
                &url,
                mime,
                bytes,
                if cover { "cover-image" } else { "" },
                false,
            );
            assets.insert(path.clone(), url);
        }
        let b = &doc.book;
        let lang = &b.language;
        let mut renderer = Renderer {
            lang,
            profile: &doc.profile,
            assets: &assets,
            classes: Default::default(),
            warnings: vec![],
        };
        let title = format!("<h1>{}</h1>", escape(&b.title));
        let para = |s: &str| {
            if s.is_empty() {
                String::new()
            } else {
                format!("<p>{}</p>", escape(s))
            }
        };
        for front in &doc.front {
            let body = match front {
                Front::Cover(path) => {
                    renderer.classes.plate = true;
                    plate(&assets[path], &b.title)
                }
                Front::HalfTitle => title.clone(),
                Front::Title => format!(
                    "{title}{}{}{}",
                    para(&b.subtitle),
                    para(&b.author),
                    para(&b.publisher)
                ),
                Front::Copyright => {
                    let mut text = format!(
                        "{}{}{}",
                        para(&b.copyright),
                        para(&b.edition),
                        para(&b.publisher)
                    );
                    if let Some(date) = b.publication_date {
                        text.push_str(&para(&date.to_string()))
                    }
                    if let Some(isbn) = &doc.profile.publication.isbn {
                        text.push_str(&para(&format!("ISBN {isbn}")))
                    }
                    if text.is_empty() {
                        continue;
                    }
                    text
                }
                Front::Dedication => {
                    for body in renderer.pages("Dedication", None, doc.dedication.as_slice()) {
                        pkg.content(lang, "Dedication", &body);
                    }
                    continue;
                }
                Front::Contents => continue,
            };
            pkg.content(lang, &b.title, &body);
        }
        let nav_position = pkg.spine.len();
        let mut nav = String::from(r#"<nav epub:type="toc"><h1>Contents</h1><ol>"#);
        for (index, section) in doc.sections.iter().enumerate() {
            let entry = &section.heading;
            for (i, body) in renderer
                .pages(&entry.label, Some(entry), &section.scenes)
                .iter()
                .enumerate()
            {
                let name = pkg.content(lang, &entry.label, body);
                if i == 0 {
                    write!(
                        nav,
                        r#"<li><a href="{name}#{}">{}</a>"#,
                        entry.id,
                        escape(&entry.label)
                    )
                    .unwrap();
                    let next = doc.toc.get(index + 1).map_or(0, |e| e.depth);
                    nav.push_str(match entry.depth.cmp(&next) {
                        std::cmp::Ordering::Less => "<ol>",
                        std::cmp::Ordering::Equal => "</li>",
                        std::cmp::Ordering::Greater => "</li></ol></li>",
                    });
                }
            }
        }
        nav.push_str("</ol></nav>");
        let narrative = pkg.spine.split_off(nav_position);
        pkg.add(
            "nav.xhtml",
            "application/xhtml+xml",
            page(lang, "Contents", &nav),
            "nav",
            doc.front.contains(&Front::Contents),
        );
        pkg.spine.push_str(&narrative);
        pkg.add(
            "style.css",
            "text/css",
            renderer.classes.stylesheet(&doc.profile, &assets),
            "",
            false,
        );
        let opf = format!(
            r#"<package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="uid" xml:lang="{lang}"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/">{}</metadata><manifest>{}</manifest><spine>{}</spine></package>"#,
            metadata(doc)?,
            pkg.manifest,
            pkg.spine
        );
        pkg.files
            .insert("EPUB/package.opf".into(), opf.into_bytes());
        pkg.files
            .insert("META-INF/container.xml".into(), CONTAINER.as_bytes().into());
        Ok((pkg, renderer.warnings))
    }
}
