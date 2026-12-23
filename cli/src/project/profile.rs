//! Typed, closed profile tables. Validation is independent of export engines.
use serde::Deserialize;
use std::collections::BTreeMap;

pub fn valid_name(s: &str) -> bool {
    s.starts_with(|c: char| c.is_ascii_lowercase())
        && s.bytes()
            .all(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || matches!(c, b'-' | b'_'))
}

pub fn valid_slug(s: &str) -> bool {
    s.starts_with(|c: char| c.is_ascii_digit() || c.is_ascii_lowercase())
        && s.bytes()
            .all(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || matches!(c, b'-' | b'_'))
}

macro_rules! choice {
    ($name:ident: $($variant:ident),+) => {
        #[derive(Debug,Clone,Copy,PartialEq,Eq,Deserialize)]
        #[serde(rename_all="kebab-case")]
        pub enum $name { $($variant),+ }
    }
}

choice!(Kind: Inline,Block);
choice!(Whitespace: Collapse,PreserveLines);
choice!(Target: Epub,Odt,Pdf);
choice!(NumberFormat: Decimal,EnglishWords);
choice!(SeparatorKind: Rule,Space,Image);
choice!(Weight: Normal,Bold);
choice!(Baseline: Normal,Super,Sub);
choice!(Alignment: Left,Right,Center,Justify);
choice!(Start: NextPage,Recto,Verso);
choice!(Position: Center,Inner,Outer);
choice!(PaginationKind: Roman,Arabic,Continuous);

#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct Registry {
    pub tags: BTreeMap<String, Tag>,
}

#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct Tag {
    pub kind: Kind,
    pub whitespace: Option<Whitespace>,
}

impl Registry {
    pub fn validate(&self) -> Result<(), String> {
        for (name, tag) in &self.tags {
            if !valid_name(name) || matches!(name.as_str(), "image" | "pagebreak") {
                return Err(format!("invalid or reserved tag {name}"));
            }
            if tag.kind == Kind::Inline && tag.whitespace == Some(Whitespace::PreserveLines) {
                return Err(format!("inline tag {name} cannot preserve lines"));
            }
        }
        Ok(())
    }
}

#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct Font {
    pub file: String,
    pub bold_file: Option<String>,
    pub italic_file: Option<String>,
    pub bold_italic_file: Option<String>,
}

// Optional values distinguish inheritance from explicit resets and allow
// target-dependent defaults to be applied after reading the discriminator.
macro_rules! table {
    (Style { $($field:ident:$ty:ty),* $(,)? }) => {
        table!(@define Style { $($field:$ty),* });
        impl Style {
            pub(crate) fn overlay(&self, inner:&Self)->Self {
                Self { $($field:inner.$field.clone().or_else(||self.$field.clone())),* }
            }
        }
    };
    ($name:ident { $($field:ident:$ty:ty),* $(,)? }) => {
        table!(@define $name { $($field:$ty),* });
    };
    (@define $name:ident { $($field:ident:$ty:ty),* }) => {
        #[derive(Debug,Clone,Default,Deserialize)]
        #[serde(deny_unknown_fields)]
        pub struct $name { $(pub $field:Option<$ty>),* }
    }
}
table!(Style {
    font: String,
    italic: bool,
    underline: bool,
    strikethrough: bool,
    small_caps: bool,
    weight: Weight,
    baseline: Baseline,
    font_size: String,
    letter_spacing: String,
    color: String,
    background: String,
    alignment: Alignment,
    paragraph_indent: String,
    margin_left: String,
    margin_right: String,
    spacing_before: String,
    spacing_after: String,
    line_height: String
});
table!(Body {
    font: String,
    font_size: String,
    line_height: String,
    paragraph_indent: String,
    justify: bool,
    hyphenation: bool,
    spacing_after: String
});
table!(Publication { isbn: String });
table!(Frontmatter {
    half_title: bool,
    title_page: bool,
    copyright: bool,
    dedication: bool,
    table_of_contents: bool
});
table!(Headings {
    chapter_label: String,
    title_separator: String,
    chapter_number_format: NumberFormat
});
table!(Typography {
    em_dashes: bool,
    ellipses: bool,
    smart_quotes: bool,
    smart_apostrophes: bool,
    open_quote: char,
    close_quote: char,
    open_secondary_quote: char,
    close_secondary_quote: char,
    apostrophe: char
});
table!(SceneSeparator {
    kind: SeparatorKind,
    width: String,
    spacing_before: String,
    spacing_after: String,
    spacing: String,
    image: String
});
table!(Cover { image: String });
table!(Epub {
    max_content_bytes: std::num::NonZeroUsize
});
pub(crate) const RECOMMENDED_PPI: u32 = 300;
table!(Images {
    minimum_ppi: std::num::NonZeroU32
});
table!(Page {
    width: String,
    height: String,
    trim_width: String,
    trim_height: String,
    facing_pages: bool
});
table!(Margins {
    left: String,
    right: String,
    top: String,
    bottom: String,
    inner: String,
    outer: String
});
table!(Bleed {
    top: String,
    bottom: String,
    inner: String,
    outer: String
});
table!(Chapters {
    start_on: Start,
    first_paragraph_indent: bool
});
table!(Parts { start_on: Start });
table!(Headers {
    enabled: bool,
    recto: String,
    verso: String
});
table!(PageNumbers {
    enabled: bool,
    position: Position
});
table!(Pagination {
    frontmatter: PaginationKind
});

#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct Profile {
    pub target: Target,
    #[serde(default)]
    pub publication: Publication,
    #[serde(default)]
    pub frontmatter: Frontmatter,
    #[serde(default)]
    pub headings: Headings,
    #[serde(default)]
    pub typography: Typography,
    #[serde(default)]
    pub scene_separator: SceneSeparator,
    #[serde(default)]
    pub fonts: BTreeMap<String, Font>,
    #[serde(default)]
    pub styles: BTreeMap<String, Style>,
    #[serde(default)]
    pub body: Body,
    pub cover: Option<Cover>,
    pub epub: Option<Epub>,
    pub page: Option<Page>,
    pub margins: Option<Margins>,
    pub bleed: Option<Bleed>,
    pub images: Option<Images>,
    #[serde(default)]
    pub image_overrides: BTreeMap<String, String>,
    pub chapters: Option<Chapters>,
    pub parts: Option<Parts>,
    pub headers: Option<Headers>,
    pub page_numbers: Option<PageNumbers>,
    pub pagination: Option<Pagination>,
}

fn isbn13(s: &str) -> bool {
    let mut count = 0;
    let mut sum = 0;
    for b in s.bytes() {
        if matches!(b, b' ' | b'-') {
            continue;
        }
        if !b.is_ascii_digit() || count == 13 {
            return false;
        }
        sum += u32::from(b - b'0') * if count % 2 == 0 { 1 } else { 3 };
        count += 1;
    }
    count == 13 && sum % 10 == 0
}

// Exact base-10 lengths. Physical units share a scale of 1/127 pt.
#[derive(Clone, Copy)]
struct Decimal {
    digits: u128,
    places: u32,
}

fn length(s: &str, units: &[&str], zero: bool) -> Result<Decimal, String> {
    let bad = || format!("invalid length {s:?}, expected {}", units.join(" or "));
    let unit = units.iter().find(|u| s.ends_with(**u)).ok_or_else(bad)?;
    let raw = &s[..s.len() - unit.len()];
    let (a, b) = raw.split_once('.').unwrap_or((raw, ""));
    if a.is_empty() || raw.ends_with('.') || !a.bytes().chain(b.bytes()).all(|n| n.is_ascii_digit())
    {
        return Err(bad());
    }
    let b = b.trim_end_matches('0');
    let n = format!("{a}{b}").parse::<u128>().map_err(|_| bad())?;
    if !zero && n == 0 {
        return Err(bad());
    }
    let scale = match *unit {
        "in" => 9144,
        "cm" => 3600,
        "mm" => 360,
        "pt" => 127,
        _ => 1,
    };
    let places = u32::try_from(b.len()).map_err(|_| bad())?;
    if *unit == "%"
        && n > 100u128
            .checked_mul(10u128.checked_pow(places).ok_or_else(bad)?)
            .ok_or_else(bad)?
    {
        return Err(bad());
    }
    Ok(Decimal {
        digits: n.checked_mul(scale).ok_or_else(bad)?,
        places,
    })
}

/// Image widths use the same decimal grammar as profile percentages,
/// with a 1% minimum instead of a strictly positive lower bound.
pub(crate) fn valid_image_width(s: &str) -> bool {
    length(s, &["%"], false).is_ok_and(|n| n.digits >= 10u128.pow(n.places))
}

fn lengths(fields: &[&Option<String>], units: &[&str], zero: bool) -> Result<(), String> {
    for v in fields.iter().filter_map(|s| s.as_deref()) {
        length(v, units, zero)?;
    }
    Ok(())
}

fn axis(
    size: &Option<String>,
    left: &Option<String>,
    right: &Option<String>,
) -> Result<(), String> {
    let units = &["in", "cm", "mm", "pt"];
    let missing = "missing page dimension or margin";
    let size = length(size.as_deref().ok_or(missing)?, units, false)?;
    let a = length(left.as_deref().ok_or(missing)?, units, true)?;
    let b = length(right.as_deref().ok_or(missing)?, units, true)?;
    let places = size.places.max(a.places).max(b.places);
    let convert = |v: Decimal| {
        10u128
            .checked_pow(places - v.places)
            .and_then(|scale| scale.checked_mul(v.digits))
            .ok_or("physical length precision overflow")
    };
    if convert(size)?
        <= convert(a)?
            .checked_add(convert(b)?)
            .ok_or("margin overflow")?
    {
        return Err("margins leave no usable page area".into());
    }
    Ok(())
}

impl Profile {
    pub(crate) fn minimum_ppi(&self) -> u32 {
        self.images
            .as_ref()
            .and_then(|i| i.minimum_ppi)
            .map_or(RECOMMENDED_PPI, |n| n.get())
    }

    pub fn resolve(&mut self, registry: &Registry) -> Result<(), String> {
        for (src, replacement) in &self.image_overrides {
            if self.image_overrides.contains_key(replacement) {
                return Err(format!(
                    "image override {src:?} points to another override key {replacement:?}"
                ));
            }
        }
        let pdf = self.target == Target::Pdf;
        let epub = self.target == Target::Epub;
        if !epub && (self.cover.is_some() || self.epub.is_some())
            || epub && (self.page.is_some() || self.margins.is_some())
            || !pdf
                && (self.images.is_some()
                    || self.bleed.is_some()
                    || self.chapters.is_some()
                    || self.parts.is_some()
                    || self.headers.is_some()
                    || self.page_numbers.is_some()
                    || self.pagination.is_some())
        {
            return Err("table not allowed for profile target".into());
        }
        if let Some(isbn) = &mut self.publication.isbn {
            if !isbn13(isbn) {
                return Err("invalid ISBN-13 checksum or syntax".into());
            }
            isbn.retain(|c| c.is_ascii_digit());
        }
        let front = &mut self.frontmatter;
        front.half_title.get_or_insert(pdf);
        for value in [
            &mut front.title_page,
            &mut front.copyright,
            &mut front.dedication,
            &mut front.table_of_contents,
        ] {
            value.get_or_insert(pdf || epub);
        }
        self.headings
            .chapter_label
            .get_or_insert_with(|| "Chapter".into());
        self.headings
            .title_separator
            .get_or_insert_with(|| " — ".into());
        self.headings
            .chapter_number_format
            .get_or_insert(NumberFormat::Decimal);
        let t = &mut self.typography;
        for v in [
            &mut t.em_dashes,
            &mut t.ellipses,
            &mut t.smart_quotes,
            &mut t.smart_apostrophes,
        ] {
            v.get_or_insert(false);
        }
        let sep = &mut self.scene_separator;
        sep.kind.get_or_insert(SeparatorKind::Rule);
        sep.width.get_or_insert_with(|| "25%".into());
        for v in [
            &mut sep.spacing,
            &mut sep.spacing_before,
            &mut sep.spacing_after,
        ] {
            v.get_or_insert_with(|| "1em".into());
        }
        lengths(&[&sep.width], &["%"], false)?;
        lengths(&[&sep.spacing_before, &sep.spacing_after], &["em"], true)?;
        lengths(&[&sep.spacing], &["em"], false)?;
        for name in self.fonts.keys() {
            if !valid_name(name) {
                return Err(format!("invalid font key {name}"));
            }
        }
        let check_font = |name: &Option<String>| -> Result<(), String> {
            if let Some(n) = name {
                if !self.fonts.contains_key(n) {
                    return Err(format!("undeclared font {n}"));
                }
            }
            Ok(())
        };
        let b = &mut self.body;
        if epub {
            if b.font.is_some()
                || b.font_size.is_some()
                || b.justify.is_some()
                || b.hyphenation.is_some()
            {
                return Err("EPUB body must preserve reader typography".into());
            }
            self.epub
                .get_or_insert_with(Epub::default)
                .max_content_bytes
                .get_or_insert(std::num::NonZeroUsize::new(250000).unwrap());
        } else {
            if pdf {
                if b.font.is_none()
                    || b.font_size.is_none()
                    || b.line_height.is_none()
                    || b.paragraph_indent.is_none()
                {
                    return Err("PDF requires body font, size, line height and indent".into());
                }
            } else {
                b.font_size.get_or_insert_with(|| "12pt".into());
                b.line_height.get_or_insert_with(|| "2em".into());
                b.paragraph_indent.get_or_insert_with(|| "0em".into());
            }
            b.spacing_after.get_or_insert_with(|| "0em".into());
            b.justify.get_or_insert(pdf);
            b.hyphenation.get_or_insert(pdf);
        }
        check_font(&b.font)?;
        lengths(&[&b.font_size], &["pt"], false)?;
        lengths(&[&b.line_height], &["em"], false)?;
        lengths(&[&b.paragraph_indent, &b.spacing_after], &["em"], true)?;
        for (name, s) in &self.styles {
            let tag = registry
                .tags
                .get(name)
                .ok_or_else(|| format!("unregistered style {name}"))?;
            check_font(&s.font)?;
            let block = [
                &s.paragraph_indent,
                &s.margin_left,
                &s.margin_right,
                &s.spacing_before,
                &s.spacing_after,
            ];
            if (tag.kind == Kind::Inline
                && (block.iter().any(|v| v.is_some())
                    || s.alignment.is_some()
                    || s.line_height.is_some()))
                || (tag.kind == Kind::Block && s.baseline.is_some())
            {
                return Err(format!("invalid property for style {name}"));
            }
            let units: &[&str] = if epub { &["em"] } else { &["em", "pt"] };
            lengths(&block, units, true)?;
            lengths(&[&s.font_size], units, false)?;
            lengths(&[&s.letter_spacing], &["em"], true)?;
            lengths(&[&s.line_height], &["em"], false)?;
            for color in [&s.color, &s.background].into_iter().flatten() {
                if color.len() != 7
                    || !color.starts_with('#')
                    || !color.bytes().skip(1).all(|c| c.is_ascii_hexdigit())
                {
                    return Err(format!("invalid color in {name}"));
                }
            }
        }
        if !epub {
            self.geometry()?;
        }
        Ok(())
    }

    fn geometry(&mut self) -> Result<(), String> {
        let page = self.page.get_or_insert_with(Page::default);
        let m = self.margins.get_or_insert_with(Margins::default);
        if self.target == Target::Odt {
            if page.trim_width.is_some()
                || page.trim_height.is_some()
                || page.facing_pages.is_some()
                || m.inner.is_some()
                || m.outer.is_some()
            {
                return Err("print-only page property in ODT".into());
            }
            page.width.get_or_insert_with(|| "210mm".into());
            page.height.get_or_insert_with(|| "297mm".into());
            for v in [&mut m.left, &mut m.right, &mut m.top, &mut m.bottom] {
                v.get_or_insert_with(|| "25mm".into());
            }
            axis(&page.width, &m.left, &m.right)?;
            return axis(&page.height, &m.top, &m.bottom);
        }
        if page.width.is_some() || page.height.is_some() || m.left.is_some() || m.right.is_some() {
            return Err("ODT-only page property in PDF".into());
        }
        axis(&page.trim_width, &m.inner, &m.outer)?;
        axis(&page.trim_height, &m.top, &m.bottom)?;
        let facing = *page.facing_pages.get_or_insert(true);
        let bleed = self.bleed.get_or_insert_with(Bleed::default);
        for v in [
            &mut bleed.top,
            &mut bleed.bottom,
            &mut bleed.inner,
            &mut bleed.outer,
        ] {
            length(
                v.get_or_insert_with(|| "0mm".into()),
                &["in", "cm", "mm", "pt"],
                true,
            )?;
        }
        let chapters = self.chapters.get_or_insert_with(Chapters::default);
        chapters.first_paragraph_indent.get_or_insert(false);
        let parts = self.parts.get_or_insert_with(Parts::default);
        chapters.start_on.get_or_insert(Start::NextPage);
        parts.start_on.get_or_insert(if facing {
            Start::Recto
        } else {
            Start::NextPage
        });
        if !facing
            && [chapters.start_on, parts.start_on]
                .iter()
                .any(|v| *v != Some(Start::NextPage))
        {
            return Err("parity requires facing pages".into());
        }
        let headers = self.headers.get_or_insert_with(Headers::default);
        headers.enabled.get_or_insert(true);
        headers.recto.get_or_insert_with(|| "{author}".into());
        headers.verso.get_or_insert_with(|| "{book_title}".into());
        for text in [&headers.recto, &headers.verso].into_iter().flatten() {
            if text
                .replace("{author}", "")
                .replace("{book_title}", "")
                .replace("{chapter_title}", "")
                .contains(['{', '}'])
            {
                return Err("invalid header placeholder".into());
            }
        }
        let nums = self.page_numbers.get_or_insert_with(PageNumbers::default);
        nums.enabled.get_or_insert(true);
        nums.position.get_or_insert(Position::Center);
        self.pagination
            .get_or_insert_with(Pagination::default)
            .frontmatter
            .get_or_insert(PaginationKind::Roman);
        Ok(())
    }
}

impl Font {
    pub(crate) fn face(&self, style: &Style) -> Result<&str, &'static str> {
        match (
            style.weight == Some(Weight::Bold),
            style.italic == Some(true),
        ) {
            (true, true) => self.bold_italic_file.as_deref().ok_or("bold_italic_file"),
            (true, false) => self.bold_file.as_deref().ok_or("bold_file"),
            (false, true) => self.italic_file.as_deref().ok_or("italic_file"),
            _ => Ok(&self.file),
        }
    }
}

pub(crate) fn points(value: &str, em: f64) -> f64 {
    let (n, unit) = value.split_at(value.len() - 2);
    // Decimal syntax and supported units were checked by Profile::resolve.
    n.parse::<f64>().unwrap()
        * match unit {
            "pt" => 1.,
            "em" => em,
            "in" => 72.,
            "cm" => 72. / 2.54,
            "mm" => 72. / 25.4,
            _ => unreachable!(),
        }
}
