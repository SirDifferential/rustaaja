use super::{NS, escape};
use crate::{
    compiler::Context,
    project::{
        Project, Result, issue,
        profile::{Alignment, Baseline, Profile, Weight},
    },
};
use std::collections::BTreeMap;
use std::fmt::Write;

pub(super) use crate::project::profile::points as pt;
pub(super) fn length(points: f64) -> String {
    let value = format!("{points:.6}");
    format!("{}pt", value.trim_end_matches('0').trim_end_matches('.'))
}

pub(super) struct Styles<'a> {
    pub profile: &'a Profile,
    pub size: f64,
    pub width: f64,
    pub height: f64,
    pub fonts: BTreeMap<String, String>,
    named: BTreeMap<(String, String), String>,
    definitions: String,
}

impl<'a> Styles<'a> {
    pub fn new(p: &'a Profile) -> Self {
        let page = p.page.as_ref().unwrap();
        let m = p.margins.as_ref().unwrap();
        let physical = |v: &Option<String>| pt(v.as_ref().unwrap(), 0.);
        Self {
            profile: p,
            size: physical(&p.body.font_size),
            width: physical(&page.width) - physical(&m.left) - physical(&m.right),
            height: physical(&page.height) - physical(&m.top) - physical(&m.bottom),
            fonts: BTreeMap::new(),
            named: BTreeMap::new(),
            definitions: String::new(),
        }
    }

    fn size_at(&self, ctx: &Context) -> f64 {
        match (&ctx.tag, &ctx.parent) {
            (Some((tag, _)), Some(parent)) => {
                let outer = self.size_at(parent);
                self.profile.styles[tag]
                    .font_size
                    .as_deref()
                    .map_or(outer, |v| pt(v, outer))
            }
            _ => self.size,
        }
    }

    fn text(&mut self, project: &Project, ctx: &Context) -> Result<String> {
        let s = &ctx.style;
        let size = self.size_at(ctx);
        if !size.is_finite() || length(size) == "0pt" {
            return Err(issue("E0302", "", "unrepresentable ODT text size"));
        }
        let mut out = format!(r#" fo:font-size="{}""#, length(size));
        if let Some(key) = &s.font {
            if !self.fonts.contains_key(key) {
                let path = &self.profile.fonts[key].file;
                let data = project.root.bytes(path)?;
                let face = ttf_parser::Face::parse(&data, 0)
                    .map_err(|_| issue("E0303", path, "invalid font"))?;
                let family = face
                    .names()
                    .into_iter()
                    .find(|n| n.name_id == ttf_parser::name_id::FAMILY && n.is_unicode())
                    .and_then(|n| n.to_string())
                    .filter(|s| !s.trim().is_empty())
                    .ok_or_else(|| issue("E0303", path, "font has no usable family name"))?;
                self.fonts.insert(key.clone(), family);
            }
            write!(out, r#" style:font-name="Font-{key}""#).unwrap();
        }
        for (attr, value) in [
            (
                "fo:font-style",
                s.italic.map(|v| if v { "italic" } else { "normal" }),
            ),
            (
                "fo:font-weight",
                s.weight
                    .map(|v| if v == Weight::Bold { "bold" } else { "normal" }),
            ),
            (
                "fo:font-variant",
                s.small_caps
                    .map(|v| if v { "small-caps" } else { "normal" }),
            ),
            (
                "style:text-underline-style",
                s.underline.map(|v| if v { "solid" } else { "none" }),
            ),
            (
                "style:text-line-through-style",
                s.strikethrough.map(|v| if v { "solid" } else { "none" }),
            ),
            (
                "style:text-position",
                s.baseline.map(|v| match v {
                    Baseline::Super => "super 58%",
                    Baseline::Sub => "sub 58%",
                    Baseline::Normal => "0% 100%",
                }),
            ),
            ("fo:color", s.color.as_deref()),
            ("fo:background-color", s.background.as_deref()),
        ] {
            if let Some(value) = value {
                write!(out, r#" {attr}="{value}""#).unwrap()
            }
        }
        if let Some(value) = &s.letter_spacing {
            write!(out, r#" fo:letter-spacing="{}""#, length(pt(value, size))).unwrap()
        }
        Ok(out)
    }

    // Intern the final property sets so repeated and equivalent nestings
    // share named styles, regardless of scene, chapter or source tag.
    pub fn named(&mut self, role: &str, paragraph: &str, text: &str, new_page: bool) -> String {
        let family = if role == "Text" { "text" } else { "paragraph" };
        let mut props = String::new();
        if family == "paragraph" {
            let boundary = if new_page {
                r#" fo:break-before="page""#
            } else {
                ""
            };
            write!(props, "<style:paragraph-properties{boundary}{paragraph}/>").unwrap();
        }
        if !text.is_empty() {
            write!(props, "<style:text-properties{text}/>").unwrap()
        }
        let key = (role.to_owned(), props);
        if let Some(name) = self.named.get(&key) {
            return name.clone();
        }
        let name = format!("{role}{}", self.named.len() + 1);
        write!(
            self.definitions,
            r#"<style:style style:name="{name}" style:family="{family}">{}</style:style>"#,
            key.1
        )
        .unwrap();
        self.named.insert(key, name.clone());
        name
    }

    pub fn character(&mut self, project: &Project, ctx: &Context) -> Result<String> {
        let text = self.text(project, ctx)?;
        Ok(self.named("Text", "", &text, false))
    }

    // Writer adds adjacent paragraph margins. Count the opening block's
    // own top margin toward the gap below the heading.
    pub fn heading_gap(&self, scene: Option<&crate::compiler::Scene>, gap: f64) -> f64 {
        let Some(block) = scene.and_then(|s| s.blocks.first()) else {
            return 0.;
        };
        if block.break_before || !matches!(block.content, crate::compiler::Content::Paragraph(_)) {
            return 0.;
        }
        let ctx = &block.context;
        let before = ctx
            .style
            .spacing_before
            .as_deref()
            .map_or(0., |v| pt(v, self.size_at(ctx)));
        (gap - before).max(0.)
    }

    pub fn paragraph(
        &mut self,
        project: &Project,
        ctx: &Context,
        new_page: bool,
    ) -> Result<String> {
        let size = self.size_at(ctx);
        let s = &ctx.style;
        let align = match s
            .alignment
            .unwrap_or(if self.profile.body.justify == Some(true) {
                Alignment::Justify
            } else {
                Alignment::Left
            }) {
            Alignment::Left => "left",
            Alignment::Right => "right",
            Alignment::Center => "center",
            Alignment::Justify => "justify",
        };
        let mut props = format!(r#" fo:text-align="{align}""#);
        for (name, value) in [
            ("text-indent", &s.paragraph_indent),
            ("margin-left", &s.margin_left),
            ("margin-right", &s.margin_right),
            ("margin-top", &s.spacing_before),
            ("margin-bottom", &s.spacing_after),
        ] {
            if let Some(value) = value {
                write!(props, r#" fo:{name}="{}""#, length(pt(value, size))).unwrap()
            }
        }
        if let Some(v) = &s.line_height {
            write!(props, r#" fo:line-height="{}%""#, pt(v, 100.)).unwrap()
        }
        let text = self.text(project, ctx)?;
        Ok(self.named("Body", &props, &text, new_page))
    }

    pub fn xml(&mut self, project: &Project) -> Result<String> {
        let p = self.profile;
        let page = p.page.as_ref().unwrap();
        let m = p.margins.as_ref().unwrap();
        let root = Context {
            tag: None,
            parent: None,
            style: crate::project::profile::Style {
                font: p.body.font.clone(),
                ..Default::default()
            },
        };
        let default = self.text(project, &root)?;
        let lang = &project.book.language;
        let tag = language_tags::LanguageTag::parse(lang)
            .map_err(|_| issue("E0302", "book.toml", "invalid book language"))?;
        let language = tag.primary_language();
        let country = tag
            .region()
            .filter(|r| r.len() == 2)
            .map(|s| format!(r#" fo:country="{}""#, s.to_ascii_uppercase()))
            .unwrap_or_default();
        let mut faces = String::new();
        for (key, family) in &self.fonts {
            write!(
                faces,
                r#"<style:font-face style:name="Font-{key}" svg:font-family="{}"/>"#,
                escape(family)
            )
            .unwrap();
        }
        let orientation =
            if pt(page.width.as_ref().unwrap(), 0.) > pt(page.height.as_ref().unwrap(), 0.) {
                "landscape"
            } else {
                "portrait"
            };
        Ok(format!(
            r#"<office:document-styles {NS}>
<office:font-face-decls>{faces}</office:font-face-decls>
<office:styles>
<style:default-style style:family="paragraph"><style:text-properties{default} fo:language="{language}"{country} style:rfc-language-tag="{lang}" fo:hyphenate="{}"/></style:default-style>
{}
</office:styles>
<office:automatic-styles><style:page-layout style:name="Layout"><style:page-layout-properties fo:page-width="{}" fo:page-height="{}" style:print-orientation="{orientation}" fo:margin-left="{}" fo:margin-right="{}" fo:margin-top="{}" fo:margin-bottom="{}"/></style:page-layout></office:automatic-styles>
<office:master-styles><style:master-page style:name="Standard" style:page-layout-name="Layout"/></office:master-styles>
</office:document-styles>"#,
            p.body.hyphenation.unwrap(),
            self.definitions,
            page.width.as_ref().unwrap(),
            page.height.as_ref().unwrap(),
            m.left.as_ref().unwrap(),
            m.right.as_ref().unwrap(),
            m.top.as_ref().unwrap(),
            m.bottom.as_ref().unwrap()
        ))
    }
}
