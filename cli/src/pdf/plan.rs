use super::*;
use crate::{
    SourceSpan,
    compiler::{Block, Content, Context, Front, Kind, Origin, ResolvedImage, Scene},
    markup::{Crop, Layout},
    project::profile::{
        Alignment, Baseline, PaginationKind, Position, RECOMMENDED_PPI, SeparatorKind, Start,
        Weight,
    },
};
use std::collections::BTreeMap;
use ttf_parser::{Face, Tag, name_id};

#[derive(Serialize)]
pub(super) struct Plan {
    geometry: Geometry,
    font: String,
    size: f64,
    lang: String,
    hyphenate: bool,
    position: &'static str,
    pub roman: bool,
    pub chunks: Vec<Value>,
    pub toc: Vec<Value>,
}

struct Font<'a> {
    family: String,
    postscript: String,
    face: Face<'a>,
}
impl Font<'_> {
    fn check(&self, text: &str, path: &str, span: Option<SourceSpan>) -> Result<()> {
        for c in text.chars().filter(|c| !c.is_control()) {
            if self.face.glyph_index(c).is_none() {
                let mut d = issue(
                    "E0303",
                    path,
                    format!("{} lacks glyph U+{:04X}", self.postscript, c as u32),
                );
                d.span = span;
                return Err(d);
            }
        }
        Ok(())
    }
}
struct Image {
    path: String,
    width: f64,
    height: f64,
}
struct Builder<'a> {
    doc: &'a ResolvedDocument,
    warnings: &'a mut Vec<Diagnostic>,
    plan: Plan,
    faces: BTreeMap<String, Font<'a>>,
    used: BTreeSet<String>,
    images: BTreeMap<String, Image>,
    main: bool,
    chapter: String,
    first: bool,
}

impl Geometry {
    fn plate_scale(self, layout: &Layout, width: f64, height: f64) -> (f64, &'static str) {
        match layout {
            Layout::FullPage { .. } => {
                let (w, h) = self.sheet();
                ((w / width).max(h / height), "full-page image after crop")
            }
            Layout::FullPageFit { width: fraction } => (
                self.inline_width(width, height, percent(fraction), 0.) / width,
                "fitted full-page image",
            ),
            Layout::Inline { .. } => unreachable!(),
        }
    }

    // Offsets from the media box, including bleed. On facing pages the
    // left edge of the text area changes with physical page parity.
    fn plate_offsets(self, layout: &Layout, iw: f64, ih: f64) -> ([f64; 2], f64) {
        match layout {
            Layout::FullPage { crop } => {
                let (w, h) = self.sheet();
                let x = (w - iw)
                    * match crop {
                        Crop::Left => 0.,
                        Crop::Right => 1.,
                        _ => 0.5,
                    };
                let y = (h - ih)
                    * match crop {
                        Crop::Top => 0.,
                        Crop::Bottom => 1.,
                        _ => 0.5,
                    };
                ([x, x], y)
            }
            Layout::FullPageFit { .. } => {
                let (w, h) = self.area();
                let x = [0, 1].map(|side| self.bleed[side] + self.margin[side] + (w - iw) / 2.);
                (x, self.bleed[2] + self.margin[2] + (h - ih) / 2.)
            }
            Layout::Inline { .. } => unreachable!(),
        }
    }

    fn inline_width(self, width: f64, height: f64, fraction: f64, caption_space: f64) -> f64 {
        let (w, h) = self.area();
        (w * fraction).min((h - caption_space) * width / height)
    }
}

fn caption_space(caption: Option<&str>, size: f64) -> f64 {
    if caption.is_some() { size * 3. } else { 0. }
}

/// Mapped placements are checked before selection, even outside the excerpt.
pub(crate) fn check_override(
    profile: &Profile,
    image: &ResolvedImage,
    original: &str,
    size: &imagesize::ImageSize,
    warnings: &mut Vec<Diagnostic>,
) -> Result<()> {
    let geometry = Geometry::new(profile);
    let (w, h) = (size.width as f64, size.height as f64);
    let (placement, ppi) = match &image.layout {
        layout @ (Layout::FullPage { .. } | Layout::FullPageFit { .. }) => {
            let (scale, placement) = geometry.plate_scale(layout, w, h);
            (placement, 72. / scale)
        }
        Layout::Inline { width, caption } => {
            let size = points(profile.body.font_size.as_ref().unwrap(), 0.);
            let placed = geometry.inline_width(
                w,
                h,
                percent(width),
                caption_space(caption.as_deref(), size),
            );
            ("in-flow image", w * 72. / placed)
        }
    };
    check_resolution(
        &image.src,
        &format!("{placement} replacing {original}"),
        ppi,
        profile.minimum_ppi(),
        Some(warnings),
    )
}

// Check the actual scale before Poppler rounds the reported PPI to integers.
fn check_resolution(
    path: &str,
    placement: &str,
    ppi: f64,
    minimum: u32,
    warnings: Option<&mut Vec<Diagnostic>>,
) -> Result<()> {
    if !ppi.is_finite() || ppi < f64::from(minimum) {
        return Err(issue(
            "E0303",
            path,
            format!("{placement} gives {ppi:.1} ppi, minimum {minimum}"),
        ));
    }
    // Mapped placements have already emitted any warning during preflight.
    if let Some(warnings) = warnings.filter(|_| ppi < f64::from(RECOMMENDED_PPI)) {
        let mut d = issue(
            "W0504",
            path,
            format!("{placement} gives {ppi:.1} ppi, below the recommended {RECOMMENDED_PPI} ppi"),
        );
        d.severity = Severity::Warning;
        warnings.push(*d);
    }
    Ok(())
}

fn percent(v: &str) -> f64 {
    v.strip_suffix('%').unwrap().parse::<f64>().unwrap() / 100.
}
fn gray(v: &str) -> Result<u8> {
    if v[1..3] != v[3..5] || v[3..5] != v[5..7] {
        return Err(issue(
            "E0302",
            "",
            "PDF text and background styles require grayscale colors",
        ));
    }
    Ok(u8::from_str_radix(&v[1..3], 16).unwrap())
}
fn header(pattern: &str, doc: &ResolvedDocument, title: &str) -> String {
    let mut result = String::new();
    let mut rest = pattern;
    while let Some((before, after)) = rest.split_once('{') {
        result.push_str(before);
        let (key, tail) = after.split_once('}').unwrap();
        result.push_str(match key {
            "author" => &doc.book.author,
            "book_title" => &doc.book.title,
            _ => title,
        });
        rest = tail;
    }
    result + rest
}

impl Builder<'_> {
    fn normal(&self, text: &str) -> Result<()> {
        let p = &self.doc.profile;
        self.faces[&p.fonts[p.body.font.as_ref().unwrap()].file].check(text, "", None)
    }

    fn chunk(
        &mut self,
        kind: &str,
        title: Option<&str>,
        start: Start,
        lines: Vec<String>,
    ) -> Result<()> {
        let p = &self.doc.profile;
        let front = matches!(kind, "half" | "title" | "copyright" | "toc" | "dedication");
        let reset = !front
            && !self.main
            && p.pagination.as_ref().unwrap().frontmatter != Some(PaginationKind::Continuous);
        // A verso opening follows a counted recto even at the Arabic reset.
        if reset && start == Start::Verso {
            self.chunk("blank", None, Start::Recto, vec![])?;
            return self.chunk(kind, title, start, lines);
        }
        self.main |= !front;
        let parity = match start {
            Start::Verso => Some("even"),
            Start::Recto => Some("odd"),
            Start::NextPage if reset => Some("odd"),
            _ => None,
        };
        let heads = p.headers.as_ref().unwrap();
        let show = matches!(kind, "chapter" | "prose");
        let running = |pattern: &Option<String>| {
            (show && heads.enabled.unwrap())
                .then(|| header(pattern.as_ref().unwrap(), self.doc, &self.chapter))
        };
        let recto = running(&heads.recto);
        let verso = running(&heads.verso);
        for s in lines
            .iter()
            .map(String::as_str)
            .chain(title)
            .chain(recto.as_deref())
            .chain(verso.as_deref())
        {
            self.normal(s)?
        }
        let id = format!("s{}", self.plan.chunks.len());
        // A separator after a dedicated plate travels with the next prose.
        let mut blocks = json!([]);
        if let Some(last) = self.plan.chunks.last_mut().filter(|c| c["kind"] == "plate") {
            std::mem::swap(&mut blocks, &mut last["blocks"]);
            if kind == "plate" {
                if blocks
                    .as_array()
                    .unwrap()
                    .iter()
                    .any(|b| b["kind"] != "space")
                {
                    return Err(issue(
                        "E0302",
                        "",
                        "a visible separator cannot fit between two full-page images, set separator_after to none",
                    ));
                }
                blocks = json!([]);
            }
        }
        self.plan.chunks.push(json!({
            "id": id, "kind": kind, "front": front, "reset": reset, "parity": parity,
            "title": title, "lines": lines, "recto": recto, "verso": verso,
            "number": (show || kind == "toc") && p.page_numbers.as_ref().unwrap().enabled.unwrap(),
            "blocks": blocks
        }));
        Ok(())
    }

    fn size(&self, ctx: &Context, base: f64) -> f64 {
        if let (Some((tag, _)), Some(parent)) = (&ctx.tag, &ctx.parent) {
            let base = self.size(parent, base);
            self.doc.profile.styles[tag]
                .font_size
                .as_ref()
                .map_or(base, |v| points(v, base))
        } else {
            base
        }
    }
    fn paragraph(
        &mut self,
        path: &str,
        b: &Block,
        runs: &[crate::compiler::Run],
        dedication: bool,
    ) -> Result<Value> {
        let p = &self.doc.profile;
        let base = if dedication { 10. } else { self.plan.size };
        let size = self.size(&b.context, base);
        let s = &b.context.style;
        let em = |v: &Option<String>| v.as_ref().map_or(0., |v| points(v, size));
        let align = match s.alignment.unwrap_or(if p.body.justify.unwrap() {
            Alignment::Justify
        } else {
            Alignment::Left
        }) {
            Alignment::Left => "left",
            Alignment::Right => "right",
            Alignment::Center => "center",
            Alignment::Justify => "justify",
        };
        let mut indent = em(&s.paragraph_indent);
        if self.first
            && !p.chapters.as_ref().unwrap().first_paragraph_indent.unwrap()
            && b.context.tag.is_none()
        {
            indent = 0.
        }
        self.first = false;
        let mut text = vec![];
        for r in runs {
            if r.origin == Origin::HardLineBreak {
                text.push(Value::Null);
                continue;
            }
            let style = &r.context.style;
            let file = p.fonts[style.font.as_ref().unwrap()]
                .face(style)
                .map_err(|key| issue("E0303", path, format!("missing {key}")))?;
            let face = &self.faces[file];
            face.check(&r.text, path, Some(r.span))?;
            if !r.text.trim().is_empty() {
                self.used.insert(face.postscript.clone());
            }
            let caps = style.small_caps == Some(true);
            if caps
                && face
                    .face
                    .tables()
                    .gsub
                    .is_none_or(|t| t.features.find(Tag::from_bytes(b"smcp")).is_none())
            {
                return Err(issue(
                    "E0302",
                    path,
                    format!("{} lacks OpenType small caps", face.family),
                ));
            }
            let mut font_size = self.size(&r.context, base);
            let shift = match style.baseline {
                Some(Baseline::Super) => -0.35 * font_size,
                Some(Baseline::Sub) => 0.2 * font_size,
                _ => 0.,
            };
            if shift != 0. {
                font_size *= 0.7
            }
            if !font_size.is_finite() || font_size < 7. {
                return Err(issue("E0302", path, "print text must be at least 7pt"));
            }
            let color = style.color.as_deref().map(gray).transpose()?.unwrap_or(0);
            let bg = style.background.as_deref().map(gray).transpose()?;
            if bg.is_some_and(|v| v > 229 && v != 255) || color == bg.unwrap_or(255) {
                return Err(issue(
                    "E0302",
                    path,
                    "print background needs at least 10% fill and visible text",
                ));
            }
            text.push(json!({
                "value": r.text, "font": face.family, "size": font_size, "shift": shift,
                "color": color, "bg": bg, "caps": caps, "italic": style.italic == Some(true),
                "bold": style.weight == Some(Weight::Bold), "under": style.underline == Some(true),
                "strike": style.strikethrough == Some(true),
                "track": style.letter_spacing.as_ref().map_or(0., |v| points(v, 1.))
            }));
        }
        let (align, indent, line) = if dedication && b.context.tag.is_none() {
            ("center", 0., 1.305)
        } else {
            (align, indent, points(s.line_height.as_ref().unwrap(), 1.))
        };
        Ok(json!({
            "kind": "para", "runs": text, "align": align, "size": size, "indent": indent,
            "line": line,
            "left": em(&s.margin_left), "right": em(&s.margin_right),
            "before": em(&s.spacing_before), "after": em(&s.spacing_after)
        }))
    }

    fn push(&mut self, b: Value) {
        self.plan.chunks.last_mut().unwrap()["blocks"]
            .as_array_mut()
            .unwrap()
            .push(b)
    }
    fn image(
        &mut self,
        path: &str,
        fraction: f64,
        caption: Option<&str>,
        mapped: bool,
    ) -> Result<Value> {
        let img = &self.images[path];
        if let Some(s) = caption {
            self.normal(s)?
        }
        let width = self.plan.geometry.inline_width(
            img.width,
            img.height,
            fraction,
            caption_space(caption, self.plan.size),
        );
        check_resolution(
            path,
            "in-flow image",
            img.width * 72. / width,
            self.doc.profile.minimum_ppi(),
            (!mapped).then_some(&mut *self.warnings),
        )?;
        Ok(
            json!({"kind":"image","path":img.path,"width":width,"caption":caption,"before":self.plan.size,"after":self.plan.size}),
        )
    }
    fn scene(&mut self, scene: &Scene, dedication: bool) -> Result<()> {
        for (i, b) in scene.blocks.iter().enumerate() {
            if let Content::Image(img) = &b.content {
                if img.layout.is_plate() {
                    self.chunk(
                        if dedication { "dedication" } else { "plate" },
                        None,
                        Start::NextPage,
                        vec![],
                    )?;
                    let image = &self.images[&img.src];
                    let geometry = self.plan.geometry;
                    let (scale, placement) =
                        geometry.plate_scale(&img.layout, image.width, image.height);
                    check_resolution(
                        &img.src,
                        placement,
                        72. / scale,
                        self.doc.profile.minimum_ppi(),
                        img.original.is_none().then_some(&mut *self.warnings),
                    )?;
                    let (iw, ih) = (scale * image.width, scale * image.height);
                    let (x, y) = geometry.plate_offsets(&img.layout, iw, ih);
                    let c = self.plan.chunks.last_mut().unwrap();
                    c["kind"] = json!("plate");
                    c["image"] = json!({"path":image.path,"w":iw,"h":ih,"x":x,"y":y});
                    continue;
                }
            }
            if b.break_before || dedication && i == 0 {
                self.chunk(
                    if dedication { "dedication" } else { "prose" },
                    (dedication && i == 0).then_some("Dedication"),
                    Start::NextPage,
                    vec![],
                )?;
            }
            let item = match &b.content {
                Content::Paragraph(runs) => self.paragraph(&scene.path, b, runs, dedication)?,
                Content::Image(img) => match &img.layout {
                    Layout::Inline { width, caption } => self.image(
                        &img.src,
                        percent(width),
                        caption.as_deref(),
                        img.original.is_some(),
                    )?,
                    _ => unreachable!(),
                },
            };
            self.push(item)
        }
        if let Some(kind) = scene.separator_after {
            let s = &self.doc.profile.scene_separator;
            let size = self.plan.size;
            let em = |v: &Option<String>| points(v.as_ref().unwrap(), size);
            let fraction = percent(s.width.as_ref().unwrap());
            let mut item = match kind {
                SeparatorKind::Space => json!({"kind":"space","gap":em(&s.spacing)}),
                SeparatorKind::Rule => {
                    json!({"kind":"rule","width":fraction*self.plan.geometry.area().0})
                }
                SeparatorKind::Image => {
                    let mut b = self.image(s.image.as_ref().unwrap(), fraction, None, false)?;
                    b["kind"] = json!("divider");
                    b
                }
            };
            item["before"] = json!(em(&s.spacing_before));
            item["after"] = json!(em(&s.spacing_after));
            self.push(item)
        }
        Ok(())
    }
    fn layout(&mut self) -> Result<()> {
        let doc = self.doc;
        let b = &doc.book;
        let strings = |ss: &[&str]| {
            ss.iter()
                .filter(|s| !s.is_empty())
                .map(|s| s.to_string())
                .collect()
        };
        for f in &doc.front {
            match f {
                Front::HalfTitle => self.chunk(
                    "half",
                    Some(&b.title.to_uppercase()),
                    Start::NextPage,
                    vec![],
                )?,
                Front::Title => self.chunk(
                    "title",
                    Some(&b.title.to_uppercase()),
                    Start::NextPage,
                    vec![b.subtitle.clone(), b.author.clone(), b.publisher.clone()],
                )?,
                Front::Copyright => self.chunk(
                    "copyright",
                    None,
                    Start::NextPage,
                    strings(&[
                        &b.copyright,
                        &b.edition,
                        &b.publisher,
                        &b.publication_date
                            .map(|d| d.to_string())
                            .unwrap_or_default(),
                        &format!("ISBN {}", doc.profile.publication.isbn.as_ref().unwrap()),
                    ]),
                )?,
                Front::Dedication => self.scene(doc.dedication.as_ref().unwrap(), true)?,
                Front::Contents => self.chunk("toc", Some("Contents"), Start::NextPage, vec![])?,
                Front::Cover(_) => {
                    return Err(issue("E0302", "", "print interior cannot contain a cover"));
                }
            }
        }
        for section in &doc.sections {
            self.chapter = section.heading.label.clone();
            self.first = true;
            self.chunk(
                if section.kind == Kind::Part {
                    "part"
                } else {
                    "chapter"
                },
                Some(&section.heading.label),
                section.start,
                vec![],
            )?;
            self.plan.chunks.last_mut().unwrap()["numbered"] = json!(section.number.is_some());
            if doc.front.contains(&Front::Contents) {
                self.plan.toc.push(json!({"id":self.plan.chunks.last().unwrap()["id"],"title":section.heading.label,"depth":section.heading.depth}));
            }
            for scene in &section.scenes {
                self.scene(scene, false)?
            }
        }
        Ok(())
    }
}

pub(super) fn build(
    project: &Project,
    doc: &ResolvedDocument,
    g: Geometry,
    dir: &Path,
    members: &mut Vec<String>,
    warnings: &mut Vec<Diagnostic>,
) -> Result<(Plan, BTreeSet<String>)> {
    let p = &doc.profile;
    let mut buffers = BTreeMap::new();
    let mut images = BTreeMap::new();
    for (i, path) in doc.assets.iter().enumerate() {
        let data = project.root.bytes(path)?;
        if path.starts_with("assets/fonts/") {
            let name = format!(
                "fonts/f{i}.{}",
                if data.starts_with(b"OTTO") {
                    "otf"
                } else {
                    "ttf"
                }
            );
            members.push(name.clone());
            write(&dir.join(&name), &data)?;
            buffers.insert(path.clone(), data);
        } else {
            let name = format!(
                "a{i}.{}",
                if data.starts_with(b"\x89PNG") {
                    "png"
                } else {
                    "jpg"
                }
            );
            let size = imagesize::blob_size(&data)
                .map_err(|_| issue("E0303", path, "unreadable image"))?;
            members.push(name.clone());
            write(&dir.join(&name), &data)?;
            images.insert(
                path.clone(),
                Image {
                    path: name,
                    width: size.width as f64,
                    height: size.height as f64,
                },
            );
        }
    }
    let mut faces = BTreeMap::new();
    for (path, data) in &buffers {
        let face = Face::parse(data, 0).map_err(|_| issue("E0303", path, "invalid font"))?;
        let name = |id| {
            face.names()
                .into_iter()
                .filter(|n| n.name_id == id)
                .find_map(|n| n.to_string())
                .ok_or_else(|| issue("E0303", path, "missing font name"))
        };
        let family = name(name_id::TYPOGRAPHIC_FAMILY).or_else(|_| name(name_id::FAMILY))?;
        let postscript = name(name_id::POST_SCRIPT_NAME)?;
        faces.insert(
            path.clone(),
            Font {
                family,
                postscript,
                face,
            },
        );
    }
    let normal = &faces[&p.fonts[p.body.font.as_ref().unwrap()].file];
    let size = points(p.body.font_size.as_ref().unwrap(), 0.);
    if size < 7. {
        return Err(issue("E0302", "", "print body must be at least 7pt"));
    }
    if !doc.partial && !doc.front.contains(&Front::Copyright) {
        warning(
            warnings,
            "ISBN is required but the copyright page is disabled",
        )
    }
    let pagination = p.pagination.as_ref().unwrap().frontmatter.unwrap();
    let position = match p.page_numbers.as_ref().unwrap().position.unwrap() {
        Position::Inner => "inner",
        Position::Outer => "outer",
        Position::Center => "center",
    };
    let plan = Plan {
        geometry: g,
        font: normal.family.clone(),
        size,
        lang: doc.book.language.split('-').next().unwrap().to_lowercase(),
        hyphenate: p.body.hyphenation.unwrap(),
        position,
        roman: pagination == PaginationKind::Roman,
        chunks: vec![],
        toc: vec![],
    };
    let used = BTreeSet::from([normal.postscript.clone()]);
    let mut builder = Builder {
        doc,
        warnings,
        plan,
        faces,
        used,
        images,
        chapter: String::new(),
        first: false,
        main: false,
    };
    builder.layout()?;
    Ok((builder.plan, builder.used))
}

#[test]
fn fitted_plates_use_the_mirrored_text_area_and_respect_its_height() {
    let g = Geometry {
        width: 400.,
        height: 600.,
        facing: true,
        margin: [60., 20., 40., 60.],
        bleed: [0., 8., 5., 8.],
    };
    let layout = Layout::FullPageFit {
        width: "75%".into(),
    };
    for (w, h, scale, x, y) in [
        (800., 400., 0.3, [100., 68.], 235.),
        (200., 1000., 0.5, [170., 138.], 45.),
    ] {
        assert_eq!(g.plate_scale(&layout, w, h).0, scale);
        assert_eq!(g.plate_offsets(&layout, w * scale, h * scale), (x, y));
    }
}
