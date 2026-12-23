use crate::project::profile::{Alignment, Baseline, Profile, Style, Weight};
use std::collections::{BTreeMap, BTreeSet};
use std::fmt::Write;

#[derive(Default)]
pub(super) struct Classes {
    pub tags: BTreeSet<String>,
    pub widths: BTreeMap<String, usize>,
    pub decorations: BTreeSet<&'static str>,
    pub plate: bool,
    pub divider: bool,
    pub gap: bool,
}

fn properties(s: &Style) -> String {
    let mut css = String::new();
    if let Some(key) = &s.font {
        write!(css, "font-family: 'f-{key}';").unwrap()
    }
    for (name, value) in [
        ("font-size", s.font_size.as_deref()),
        ("letter-spacing", s.letter_spacing.as_deref()),
        ("color", s.color.as_deref()),
        ("background-color", s.background.as_deref()),
        ("margin-left", s.margin_left.as_deref()),
        ("margin-right", s.margin_right.as_deref()),
        ("margin-top", s.spacing_before.as_deref()),
        ("margin-bottom", s.spacing_after.as_deref()),
        ("text-indent", s.paragraph_indent.as_deref()),
        ("line-height", s.line_height.as_deref()),
        (
            "font-style",
            s.italic.map(|v| if v { "italic" } else { "normal" }),
        ),
        (
            "font-variant",
            s.small_caps
                .map(|v| if v { "small-caps" } else { "normal" }),
        ),
        (
            "font-weight",
            s.weight.map(|v| match v {
                Weight::Normal => "normal",
                Weight::Bold => "bold",
            }),
        ),
        (
            "vertical-align",
            s.baseline.map(|v| match v {
                Baseline::Normal => "baseline",
                Baseline::Super => "super",
                Baseline::Sub => "sub",
            }),
        ),
        (
            "text-align",
            s.alignment.map(|v| match v {
                Alignment::Left => "left",
                Alignment::Right => "right",
                Alignment::Center => "center",
                Alignment::Justify => "justify",
            }),
        ),
    ] {
        if let Some(value) = value {
            write!(css, "{name}: {value};").unwrap()
        }
    }
    css
}

impl Classes {
    pub fn stylesheet(&self, p: &Profile, assets: &BTreeMap<String, String>) -> String {
        let mut css = String::new();
        let fonts: BTreeSet<_> = self
            .tags
            .iter()
            .filter_map(|t| p.styles[t].font.as_ref())
            .collect();
        for key in fonts {
            let f = &p.fonts[key];
            for (file, weight, style) in [
                (Some(&f.file), "normal", "normal"),
                (f.bold_file.as_ref(), "bold", "normal"),
                (f.italic_file.as_ref(), "normal", "italic"),
                (f.bold_italic_file.as_ref(), "bold", "italic"),
            ] {
                if let Some(url) = file.and_then(|file| assets.get(file)) {
                    writeln!(css,"@font-face {{ font-family: 'f-{key}'; src: url('{url}'); font-weight: {weight}; font-style: {style}; }}").unwrap()
                }
            }
        }
        let body = properties(&Style {
            paragraph_indent: p.body.paragraph_indent.clone(),
            line_height: p.body.line_height.clone(),
            ..Style::default()
        });
        if !body.is_empty() {
            writeln!(css, "body {{ {body} }}").unwrap()
        }
        if let Some(gap) = &p.body.spacing_after {
            writeln!(css, "p {{ margin-bottom: {gap}; }}").unwrap()
        }
        for name in &self.tags {
            let values = properties(&p.styles[name]);
            if !values.is_empty() {
                writeln!(css, ".t-{name} {{ {values} }}").unwrap()
            }
        }
        // Decorations propagate through nested elements in CSS. Apply only
        // to leaf text, so an explicit inner false actually cancels them.
        for (name, value) in [
            ("under", "underline"),
            ("strike", "line-through"),
            ("both", "underline line-through"),
        ] {
            if self.decorations.contains(name) {
                writeln!(css, ".{name} {{ text-decoration: {value}; }}").unwrap()
            }
        }
        if !self.widths.is_empty() {
            css.push_str("figure { margin: 1em auto; text-align: center; }\n");
        }
        if self.plate || !self.widths.is_empty() || self.divider {
            css.push_str("img { max-width: 100%; height: auto; }\n");
        }
        if self.plate {
            css.push_str("body.artwork { margin: 0; padding: 0; text-indent: 0; }\n");
            css.push_str(".plate { display: flex; height: 100vh; align-items: center; justify-content: center; }\n");
            css.push_str(".plate img { display: block; margin: auto; max-height: 100vh; object-fit: contain; }\n");
        }
        for (width, i) in &self.widths {
            writeln!(css, ".w{i} {{ width: {width}; }}").unwrap()
        }
        let s = &p.scene_separator;
        if self.divider {
            writeln!(
                css,
                ".divider {{ display: block; width: {}; margin: {} auto {}; }}",
                s.width.as_ref().unwrap(),
                s.spacing_before.as_ref().unwrap(),
                s.spacing_after.as_ref().unwrap()
            )
            .unwrap();
        }
        if self.gap {
            writeln!(css, ".gap {{ height: {}; }}", s.spacing.as_ref().unwrap()).unwrap();
        }
        css
    }
}
