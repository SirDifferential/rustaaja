//! Editable ODF 1.3 text documents.
mod styles;
mod verify;
use crate::{
    Diagnostic, Severity,
    compiler::{Content, Front, Origin, ResolvedDocument, Scene},
    markup::Layout,
    project::{Project, Result, issue, profile::SeparatorKind},
    xml::escape,
};
use std::{collections::BTreeMap, fmt::Write, rc::Rc};
use styles::{Styles, length, pt};
pub(crate) use verify::verify;

pub(crate) const MIME: &str = "application/vnd.oasis.opendocument.text";
const NS: &str = r#"xmlns:office="urn:oasis:names:tc:opendocument:xmlns:office:1.0" office:version="1.3"
xmlns:text="urn:oasis:names:tc:opendocument:xmlns:text:1.0"
xmlns:style="urn:oasis:names:tc:opendocument:xmlns:style:1.0"
xmlns:fo="urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0"
xmlns:draw="urn:oasis:names:tc:opendocument:xmlns:drawing:1.0"
xmlns:svg="urn:oasis:names:tc:opendocument:xmlns:svg-compatible:1.0"
xmlns:xlink="http://www.w3.org/1999/xlink"
xmlns:dc="http://purl.org/dc/elements/1.1/"
xmlns:meta="urn:oasis:names:tc:opendocument:xmlns:meta:1.0""#;

type Files = BTreeMap<String, Vec<u8>>;
struct Picture {
    href: String,
    aspect: f64,
}
struct Writer<'a> {
    project: &'a Project,
    styles: Styles<'a>,
    pictures: BTreeMap<String, Picture>,
    content: String,
    frames: usize,
}

fn percent(s: &str) -> f64 {
    s.strip_suffix('%').unwrap().parse::<f64>().unwrap() / 100.
}

// ODF collapses literal spaces at paragraph and span boundaries.
fn prose(text: &str) -> String {
    let escaped = escape(text);
    if !escaped.starts_with(' ') && !escaped.ends_with(' ') && !escaped.contains("  ") {
        return escaped;
    }
    let mut out = String::new();
    for (i, c) in escaped.char_indices() {
        if c == ' ' && (i == 0 || i + 1 == escaped.len() || escaped.as_bytes()[i - 1] == b' ') {
            out.push_str("<text:s/>")
        } else {
            out.push(c)
        }
    }
    out
}

impl Writer<'_> {
    // Writer includes the full font line in paragraph layout. The first
    // paragraph on a page also starts inside the profile's page margins.
    fn centered(&mut self, role: &str, size: f64, top: f64, after: f64, new_page: bool) -> String {
        let margin = self.styles.profile.margins.as_ref().unwrap();
        let before = if new_page {
            (top - pt(margin.top.as_ref().unwrap(), 0.)).max(0.)
        } else {
            top
        };
        let caps = if matches!(role, "HalfTitle" | "Title") {
            r#" fo:text-transform="uppercase""#
        } else {
            ""
        };
        self.styles.named(
            role,
            &format!(
                r#" fo:text-align="center" fo:margin-top="{}" fo:margin-bottom="{}""#,
                length(before),
                length(after)
            ),
            &format!(r#" fo:font-size="{}"{caps}"#, length(size)),
            new_page && !self.content.is_empty(),
        )
    }

    fn simple(&mut self, role: &str, value: &str, size: f64, top: f64, new_page: bool) {
        if value.is_empty() {
            return;
        }
        let name = self.centered(role, size, top, 0., new_page);
        write!(
            self.content,
            r#"<text:p text:style-name="{name}">{}</text:p>"#,
            prose(value)
        )
        .unwrap();
    }

    fn image(
        &mut self,
        src: &str,
        alt: &str,
        fraction: f64,
        new_page: bool,
        spacing: &str,
        center_page: bool,
    ) -> Result<()> {
        let pic = &self.pictures[src];
        // An as-character frame shares a line with a baseline. Leave room
        // for its descent, even on an otherwise empty illustration page.
        let width = (self.styles.width * fraction).min((self.styles.height - 3.) / pic.aspect);
        if width <= 0. || length(width) == "0pt" || length(width * pic.aspect) == "0pt" {
            return Err(issue("E0302", src, "image cannot fit the ODT text area"));
        }
        let mut para = format!(r#" fo:text-align="center" fo:line-height="100%"{spacing}"#);
        if center_page {
            let top = (self.styles.height - width * pic.aspect) / 2.;
            write!(para, r#" fo:margin-top="{}""#, length(top)).unwrap();
        }
        let style = self.styles.named(
            "Illustration",
            &para,
            r#" fo:font-size="1pt""#,
            new_page && !self.content.is_empty(),
        );
        self.frames += 1;
        write!(self.content,r#"<text:p text:style-name="{style}"><draw:frame draw:name="Picture{}" text:anchor-type="as-char" svg:width="{}" svg:height="{}"><draw:image xlink:href="{}" xlink:type="simple" xlink:show="embed" xlink:actuate="onLoad"/><svg:desc>{}</svg:desc></draw:frame></text:p>"#,self.frames,length(width),length(width*pic.aspect),pic.href,escape(alt)).unwrap();
        Ok(())
    }

    fn separator(&mut self, kind: SeparatorKind, new_page: bool) -> Result<()> {
        let s = &self.styles.profile.scene_separator;
        let width = percent(s.width.as_ref().unwrap());
        let em = |v: &Option<String>| length(pt(v.as_ref().unwrap(), self.styles.size));
        let spacing = format!(
            r#" fo:margin-top="{}" fo:margin-bottom="{}""#,
            em(&s.spacing_before),
            em(&s.spacing_after)
        );
        let props = match kind {
            SeparatorKind::Image => {
                return self.image(
                    s.image.as_ref().unwrap(),
                    "",
                    width,
                    new_page,
                    &spacing,
                    false,
                );
            }
            SeparatorKind::Rule => {
                let inset = length(self.styles.width * (1. - width) / 2.);
                format!(
                    r#"{spacing} fo:margin-left="{inset}" fo:margin-right="{inset}" fo:border-bottom="0.5pt solid #000000""#
                )
            }
            SeparatorKind::Space => format!(r#" fo:line-height="{}""#, em(&s.spacing)),
        };
        let name = self
            .styles
            .named("Separator", &props, r#" fo:font-size="1pt""#, new_page);
        write!(self.content, r#"<text:p text:style-name="{name}"/>"#).unwrap();
        Ok(())
    }

    fn scene(
        &mut self,
        scene: &Scene,
        own_page: bool,
        leading: Option<SeparatorKind>,
    ) -> Result<()> {
        for (i, b) in scene.blocks.iter().enumerate() {
            let mut boundary = (b.break_before || own_page && i == 0) && !self.content.is_empty();
            if let Some(kind) = leading.filter(|_| i == 0) {
                self.separator(kind, boundary)?;
                boundary = false;
            }
            match &b.content {
                Content::Paragraph(runs) => {
                    if own_page && i == 0 {
                        let gap = self.styles.heading_gap(Some(scene), 17.);
                        let heading = self.centered("DedicationTitle", 24., 225., gap, true);
                        write!(
                            self.content,
                            r#"<text:p text:style-name="{heading}">Dedication</text:p>"#
                        )
                        .unwrap();
                    }
                    let new_page = boundary && !(own_page && i == 0);
                    let name = if own_page && b.context.tag.is_none() {
                        self.centered("Dedication", 10., 0., 0., new_page)
                    } else {
                        self.styles.paragraph(self.project, &b.context, new_page)?
                    };
                    write!(self.content, r#"<text:p text:style-name="{name}">"#).unwrap();
                    for run in runs {
                        if run.origin == Origin::HardLineBreak {
                            self.content.push_str("<text:line-break/>");
                            continue;
                        }
                        let text = prose(&run.text);
                        if Rc::ptr_eq(&run.context, &b.context) {
                            self.content.push_str(&text)
                        } else {
                            let name = self.styles.character(self.project, &run.context)?;
                            write!(
                                self.content,
                                r#"<text:span text:style-name="{name}">{text}</text:span>"#
                            )
                            .unwrap()
                        }
                    }
                    self.content.push_str("</text:p>")
                }
                Content::Image(img) => {
                    let (fraction, caption) = match &img.layout {
                        Layout::Inline { width, caption } => (percent(width), caption.as_deref()),
                        Layout::FullPage { .. } => (1., None),
                        Layout::FullPageFit { width } => (percent(width), None),
                    };
                    self.image(
                        &img.src,
                        &img.alt,
                        fraction,
                        boundary,
                        "",
                        matches!(img.layout, Layout::FullPageFit { .. }),
                    )?;
                    if let Some(text) = caption {
                        self.simple("Caption", text, self.styles.size, 0., false)
                    }
                }
            }
        }
        Ok(())
    }

    fn toc(&mut self, doc: &ResolvedDocument) {
        let title = self.centered("ContentsTitle", 24., 42., 1.5, true);
        let levels = [
            self.styles.named("Contents", "", "", false),
            self.styles
                .named("Contents", r#" fo:margin-left="12pt""#, "", false),
        ];
        write!(self.content,r#"<text:table-of-content text:name="Contents" text:protected="false"><text:table-of-content-source text:outline-level="2" text:use-outline-level="true" text:use-index-marks="false"><text:index-title-template text:style-name="{title}">Contents</text:index-title-template>"#).unwrap();
        for (i, name) in levels.iter().enumerate() {
            write!(self.content,r#"<text:table-of-content-entry-template text:outline-level="{}" text:style-name="{name}"><text:index-entry-text/><text:index-entry-tab-stop style:type="right" style:leader-char="."/><text:index-entry-page-number/></text:table-of-content-entry-template>"#,i+1).unwrap()
        }
        write!(self.content,r#"</text:table-of-content-source><text:index-body><text:index-title text:name="ContentsTitle"><text:p text:style-name="{title}">Contents</text:p></text:index-title>"#).unwrap();
        for e in &doc.toc {
            write!(
                self.content,
                r#"<text:p text:style-name="{}">{}</text:p>"#,
                levels[e.depth],
                prose(&e.label)
            )
            .unwrap()
        }
        self.content
            .push_str("</text:index-body></text:table-of-content>");
    }

    fn book(&mut self, doc: &ResolvedDocument) -> Result<()> {
        let b = &doc.book;
        for front in &doc.front {
            match front {
                Front::HalfTitle => self.simple("HalfTitle", &b.title, 40., 180., true),
                Front::Title => {
                    self.simple("Title", &b.title, 40., 36., true);
                    self.simple("Subtitle", &b.subtitle, 24., 1.5, false);
                    self.simple(
                        "Author",
                        &b.author,
                        20.,
                        if b.subtitle.is_empty() { 321. } else { 288. },
                        false,
                    );
                    self.simple("Publisher", &b.publisher, 12., 0., false);
                }
                Front::Copyright => {
                    let date = b
                        .publication_date
                        .map(|d| d.to_string())
                        .unwrap_or_default();
                    let isbn = doc
                        .profile
                        .publication
                        .isbn
                        .as_ref()
                        .map(|s| format!("ISBN {s}"))
                        .unwrap_or_default();
                    for (i, s) in [&b.copyright, &b.edition, &b.publisher, &date, &isbn]
                        .into_iter()
                        .filter(|s| !s.is_empty())
                        .enumerate()
                    {
                        self.simple(
                            "Publication",
                            s,
                            10.,
                            if i == 0 { 366. } else { 0. },
                            i == 0,
                        )
                    }
                }
                Front::Dedication => {
                    let body = self.styles.size;
                    self.styles.size = 10.;
                    self.scene(doc.dedication.as_ref().unwrap(), true, None)?;
                    self.styles.size = body;
                }
                Front::Contents => self.toc(doc),
                Front::Cover(_) => return Err(issue("E0302", "", "ODT has no cover setting")),
            }
        }
        for section in &doc.sections {
            let h = &section.heading;
            let part = section.kind == crate::compiler::Kind::Part;
            let name = if part {
                self.centered("Part", 24., 236.5, 0., true)
            } else if section.number.is_some() {
                let gap = self.styles.heading_gap(section.scenes.first(), 94.);
                self.centered("Chapter", 24., 204.5, gap, true)
            } else {
                let gap = self.styles.heading_gap(section.scenes.first(), 20.);
                self.centered("Chapter", 24., 206.5, gap, true)
            };
            write!(self.content,r#"<text:h text:style-name="{name}" text:outline-level="{}" xml:id="{}">{}</text:h>"#,h.depth+1,h.id,prose(&h.label)).unwrap();
            let mut leading = None;
            for scene in &section.scenes {
                self.scene(scene, false, leading.take())?;
                if let Some(kind) = scene.separator_after {
                    if scene
                        .blocks
                        .last()
                        .is_some_and(|b| b.content.is_fitted_plate())
                    {
                        leading = Some(kind);
                    } else {
                        self.separator(kind, false)?;
                    }
                }
            }
        }
        Ok(())
    }
}

fn metadata(doc: &ResolvedDocument) -> String {
    let b = &doc.book;
    let mut xml = format!(r#"<office:document-meta {NS}><office:meta>"#);
    for (name, value) in [
        ("dc:title", &b.title),
        ("dc:creator", &b.author),
        ("meta:initial-creator", &b.author),
        ("dc:language", &b.language),
    ] {
        write!(xml, "<{name}>{}</{name}>", escape(value)).unwrap();
    }
    let date = b
        .publication_date
        .map(|d| d.to_string())
        .unwrap_or_default();
    for (key, value) in [
        ("Subtitle", &b.subtitle),
        ("Publisher", &b.publisher),
        ("Copyright", &b.copyright),
        ("Edition", &b.edition),
        ("Publication date", &date),
        (
            "ISBN",
            doc.profile
                .publication
                .isbn
                .as_ref()
                .unwrap_or(&String::new()),
        ),
    ] {
        if !value.is_empty() {
            write!(xml,r#"<meta:user-defined meta:name="{key}" meta:value-type="string">{}</meta:user-defined>"#,escape(value)).unwrap()
        }
    }
    xml.push_str("</office:meta></office:document-meta>");
    xml
}

pub(crate) fn render(
    project: &Project,
    doc: &ResolvedDocument,
) -> Result<(Files, Vec<Diagnostic>)> {
    let mut writer = Writer {
        project,
        styles: Styles::new(&doc.profile),
        pictures: BTreeMap::new(),
        content: String::new(),
        frames: 0,
    };
    let mut files = Files::new();
    let mut manifest = format!(
        r#"<manifest:manifest xmlns:manifest="urn:oasis:names:tc:opendocument:xmlns:manifest:1.0" manifest:version="1.3"><manifest:file-entry manifest:full-path="/" manifest:version="1.3" manifest:media-type="{MIME}"/>"#
    );
    for path in doc
        .assets
        .iter()
        .filter(|s| s.starts_with("assets/images/"))
    {
        let data = project.root.bytes(path)?;
        let size = imagesize::blob_size(&data)
            .map_err(|_| issue("E0303", path, "image dimensions unavailable"))?;
        let (ext, mime) = if data.starts_with(b"\x89PNG") {
            ("png", "image/png")
        } else {
            ("jpg", "image/jpeg")
        };
        let href = format!("Pictures/image{}.{}", writer.pictures.len(), ext);
        write!(
            manifest,
            r#"<manifest:file-entry manifest:full-path="{href}" manifest:media-type="{mime}"/>"#
        )
        .unwrap();
        files.insert(href.clone(), data);
        writer.pictures.insert(
            path.clone(),
            Picture {
                href,
                aspect: size.height as f64 / size.width as f64,
            },
        );
    }
    writer.book(doc)?;
    let styles = writer.styles.xml(project)?;
    let mut warnings = vec![];
    for family in writer.styles.fonts.values() {
        let mut d = issue(
            "W0503",
            "",
            format!(
                "ODT references {family} without embedding it. Recipients need the font installed."
            ),
        );
        d.severity = Severity::Warning;
        warnings.push(*d);
    }
    let content = format!(
        r#"<office:document-content {NS}><office:body><office:text>{}</office:text></office:body></office:document-content>"#,
        writer.content
    );
    for (name, data) in [
        ("styles.xml", styles),
        ("content.xml", content),
        ("meta.xml", metadata(doc)),
    ] {
        write!(
            manifest,
            r#"<manifest:file-entry manifest:full-path="{name}" manifest:media-type="text/xml"/>"#
        )
        .unwrap();
        files.insert(name.into(), data.into_bytes());
    }
    manifest.push_str("</manifest:manifest>");
    files.insert("META-INF/manifest.xml".into(), manifest.into_bytes());
    Ok((files, warnings))
}
