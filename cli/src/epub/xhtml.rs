use super::{css::Classes, escape};
use crate::{
    Diagnostic, Severity,
    compiler::{Block, Content, Context, Entry, Origin, Scene},
    markup::Layout,
    project::{
        issue,
        profile::{Profile, SeparatorKind},
    },
};
use std::{collections::BTreeMap, fmt::Write, rc::Rc};

const PLATE_START: &str = r#"<div class="plate">"#;

pub(super) fn page(lang: &str, title: &str, content: &str) -> String {
    let body_class = if content.starts_with(PLATE_START) {
        r#" class="artwork""#
    } else {
        ""
    };
    format!(
        r#"<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops" xml:lang="{lang}" lang="{lang}"><head><title>{}</title><link rel="stylesheet" type="text/css" href="style.css"/></head><body{body_class}>{content}</body></html>"#,
        escape(title)
    )
}

// The same tag name may occur in adjacent independent scopes. Compare
// original contexts, not just class names, when retaining common parents.
fn chain(ctx: &Rc<Context>, stop: Option<&Rc<Context>>) -> Vec<Rc<Context>> {
    let mut path = vec![];
    let mut current = ctx;
    while let Some(parent) = &current.parent {
        if stop.is_some_and(|s| Rc::ptr_eq(s, current)) {
            break;
        }
        path.push(current.clone());
        current = parent;
    }
    path.reverse();
    path
}

fn transition(
    old: &[Rc<Context>],
    new: &[Rc<Context>],
    element: &str,
    classes: &mut Classes,
) -> String {
    let shared = old
        .iter()
        .zip(new)
        .take_while(|(a, b)| Rc::ptr_eq(a, b))
        .count();
    let mut s = format!("</{element}>").repeat(old.len() - shared);
    for ctx in &new[shared..] {
        let tag = &ctx.tag.as_ref().unwrap().0;
        classes.tags.insert(tag.clone());
        write!(s, r#"<{element} class="t-{tag}">"#).unwrap();
    }
    s
}

pub(super) struct Renderer<'a> {
    pub lang: &'a str,
    pub profile: &'a Profile,
    pub assets: &'a BTreeMap<String, String>,
    pub classes: Classes,
    pub warnings: Vec<Diagnostic>,
}

impl Renderer<'_> {
    fn width_class(&mut self, width: &str) -> usize {
        let next = self.classes.widths.len();
        *self.classes.widths.entry(width.to_owned()).or_insert(next)
    }

    pub(super) fn plate(&mut self, url: &str, alt: &str, width: &str) -> String {
        self.classes.plate = true;
        let i = self.width_class(width);
        format!(
            r#"{PLATE_START}<img class="w{i}" src="{url}" alt="{}"/></div>"#,
            escape(alt)
        )
    }

    fn block(&mut self, block: &Block) -> String {
        match &block.content {
            Content::Paragraph(runs) => {
                let mut s = String::from("<p>");
                let mut active = vec![];
                for run in runs {
                    let path = chain(&run.context, Some(&block.context));
                    s.push_str(&transition(&active, &path, "span", &mut self.classes));
                    active = path;
                    if run.origin == Origin::HardLineBreak {
                        s.push_str("<br/>");
                        continue;
                    }
                    let style = &run.context.style;
                    let decoration = match (
                        style.underline == Some(true),
                        style.strikethrough == Some(true),
                    ) {
                        (true, true) => "both",
                        (true, false) => "under",
                        (false, true) => "strike",
                        _ => "",
                    };
                    if decoration.is_empty() {
                        s.push_str(&escape(&run.text))
                    } else {
                        self.classes.decorations.insert(decoration);
                        write!(
                            s,
                            r#"<span class="{decoration}">{}</span>"#,
                            escape(&run.text)
                        )
                        .unwrap()
                    }
                }
                s.push_str(&"</span>".repeat(active.len()));
                s.push_str("</p>");
                s
            }
            Content::Image(img) => {
                let url = &self.assets[&img.src];
                match &img.layout {
                    Layout::FullPage { .. } => self.plate(url, &img.alt, "100%"),
                    Layout::FullPageFit { width } => self.plate(url, &img.alt, width),
                    Layout::Inline { width, caption } => {
                        let i = self.width_class(width);
                        let caption = caption
                            .as_ref()
                            .map(|s| format!("<figcaption>{}</figcaption>", escape(s)))
                            .unwrap_or_default();
                        format!(
                            r#"<figure><img class="w{i}" src="{url}" alt="{}"/>{caption}</figure>"#,
                            escape(&img.alt)
                        )
                    }
                }
            }
        }
    }

    fn separator(&mut self, kind: Option<SeparatorKind>) -> String {
        self.classes.divider |= matches!(kind, Some(SeparatorKind::Rule | SeparatorKind::Image));
        self.classes.gap |= kind == Some(SeparatorKind::Space);
        match kind {
            None => String::new(),
            Some(SeparatorKind::Rule) => r#"<hr class="divider"/>"#.into(),
            Some(SeparatorKind::Space) => r#"<div class="gap"></div>"#.into(),
            Some(SeparatorKind::Image) => {
                let url = &self.assets[self.profile.scene_separator.image.as_ref().unwrap()];
                format!(r#"<img class="divider" src="{url}" alt=""/>"#)
            }
        }
    }

    pub fn pages(&mut self, title: &str, heading: Option<&Entry>, scenes: &[Scene]) -> Vec<String> {
        let limit = self
            .profile
            .epub
            .as_ref()
            .unwrap()
            .max_content_bytes
            .unwrap()
            .get();
        let overhead = page(self.lang, title, "").len();
        let mut pages = vec![];
        let mut body = heading
            .map(|e| format!(r#"<h1 id="{}">{}</h1>"#, e.id, escape(&e.label)))
            .unwrap_or_default();
        let mut active = vec![];
        let flush = |pages: &mut Vec<String>, body: &mut String, depth: usize| {
            if !body.is_empty() {
                body.push_str(&"</div>".repeat(depth));
                pages.push(std::mem::take(body));
            }
        };
        let mut separator = None;
        for scene in scenes {
            for block in &scene.blocks {
                let markup = self.block(block);
                let art = block.content.is_plate();
                // Keep the preceding divider with prose, outside any styled block.
                if art && !body.is_empty() && separator.is_some() {
                    body.push_str(&"</div>".repeat(active.len()));
                    active.clear();
                    body.push_str(&self.separator(separator.take()));
                }
                let path = chain(&block.context, None);
                let boundary = self.separator(separator.take());
                let mut prefix = transition(&active, &path, "div", &mut self.classes);
                let size = overhead
                    + body.len()
                    + boundary.len()
                    + prefix.len()
                    + markup.len()
                    + 6 * path.len();
                if block.break_before || size > limit {
                    flush(&mut pages, &mut body, active.len());
                    active.clear();
                    prefix = transition(&active, &path, "div", &mut self.classes);
                }
                // A separator belongs outside both scene style scopes.
                if !boundary.is_empty() {
                    body.push_str(&"</div>".repeat(active.len()));
                    body.push_str(&boundary);
                    prefix = transition(&[], &path, "div", &mut self.classes);
                }
                body.push_str(&prefix);
                body.push_str(&markup);
                active = path;
                if overhead + body.len() + 6 * active.len() > limit
                    && matches!(block.content, Content::Paragraph(_))
                {
                    let mut d = issue(
                        "W0501",
                        &scene.path,
                        "paragraph exceeds the EPUB content byte target and was kept intact",
                    );
                    d.severity = Severity::Warning;
                    d.span = Some(block.span);
                    self.warnings.push(*d);
                }
                if art {
                    flush(&mut pages, &mut body, active.len());
                    active.clear()
                }
            }
            separator = scene.separator_after;
        }
        flush(&mut pages, &mut body, active.len());
        pages
    }
}
