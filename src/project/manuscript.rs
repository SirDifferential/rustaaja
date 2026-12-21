use super::{Inspection, Inventory, Project, Result, issue};
use crate::{
    Diagnostic, Severity,
    markup::{self, Block, BlockKind, Inline, InlineKind, Scene},
};
use std::collections::{BTreeSet, HashMap};

/// Scene paths link this index to the ordered manifest, including back matter.
#[derive(Debug, Default)]
pub struct Manuscript {
    pub scenes: HashMap<String, Scene>,
    pub dedication: Option<Scene>,
    pub used_tags: BTreeSet<String>,
    pub images: BTreeSet<String>,
}

pub struct Validation {
    pub inventory: Inventory,
    pub manuscript: Option<Manuscript>,
    pub diagnostics: Vec<Diagnostic>,
}

impl Project {
    pub fn parse_manuscript(&self) -> Result<Validation> {
        let inventory = self.structure.inspect_root(&self.root, Inspection::Parse)?;
        let mut reader = Reader {
            project: self,
            book: Manuscript::default(),
            diagnostics: vec![],
        };
        let mut empty_chapter = None;
        for node in &inventory.nodes {
            if node.kind == "scene" {
                match reader.read(&node.path) {
                    Some(scene) => {
                        if !scene.blocks.is_empty() {
                            empty_chapter = None;
                        }
                        reader.book.scenes.insert(node.path.clone(), scene);
                    }
                    None => empty_chapter = None,
                }
            } else {
                reader.finish_chapter(empty_chapter.take());
                if matches!(node.kind, "chapter" | "backmatter") {
                    empty_chapter = Some(node.path.as_str());
                }
            }
        }
        reader.finish_chapter(empty_chapter);
        match self.root.watch_optional("dedication.txt") {
            Ok(true) => reader.book.dedication = reader.read("dedication.txt"),
            Ok(false) => {}
            Err(d) => reader.diagnostics.push(*d),
        }
        let valid = !reader
            .diagnostics
            .iter()
            .any(|d| d.severity == Severity::Error);
        Ok(Validation {
            inventory,
            manuscript: valid.then_some(reader.book),
            diagnostics: reader.diagnostics,
        })
    }
}

struct Reader<'a> {
    project: &'a Project,
    book: Manuscript,
    diagnostics: Vec<Diagnostic>,
}

impl Reader<'_> {
    fn finish_chapter(&mut self, empty: Option<&str>) {
        if let Some(path) = empty {
            let mut d = issue("W0102", path, "chapter contains only empty scenes");
            d.severity = Severity::Warning;
            self.diagnostics.push(*d);
        }
    }

    fn read(&mut self, path: &str) -> Option<Scene> {
        let bytes = match self.project.root.bytes(path) {
            Ok(bytes) => bytes,
            Err(d) => {
                self.diagnostics.push(*d);
                return None;
            }
        };
        let parsed = markup::parse(path, &bytes, &self.project.registry);
        self.diagnostics.extend(parsed.diagnostics);
        let scene = parsed.scene?;
        self.blocks(path, &scene.blocks);
        Some(scene)
    }

    fn blocks(&mut self, path: &str, blocks: &[Block]) {
        for block in blocks {
            match &block.kind {
                BlockKind::Paragraph(items) => self.inlines(items),
                BlockKind::Styled { name, children } => {
                    self.book.used_tags.insert(name.clone());
                    self.blocks(path, children);
                }
                BlockKind::Image(image) => {
                    if !self.book.images.contains(&image.src) {
                        match self.project.asset(&image.src, None) {
                            Ok(()) => {
                                self.book.images.insert(image.src.clone());
                            }
                            Err(mut d) => {
                                d.message = format!("{}: {}", image.src, d.message);
                                d.file = Some(path.into());
                                d.span = Some(block.span);
                                self.diagnostics.push(*d);
                            }
                        }
                    }
                }
                BlockKind::PageBreak => {}
            }
        }
    }

    fn inlines(&mut self, items: &[Inline]) {
        for item in items {
            if let InlineKind::Styled { name, children } = &item.kind {
                self.book.used_tags.insert(name.clone());
                self.inlines(children);
            }
        }
    }
}

// Print requires actual faces for combinations reached through nesting,
// including combinations that only occur outside a partial selection.
impl Manuscript {
    pub(super) fn missing_faces(&self, profile: &super::profile::Profile) -> BTreeSet<String> {
        use super::profile::{Profile, Style};
        fn inline(items: &[Inline], p: &Profile, style: &Style, missing: &mut BTreeSet<String>) {
            for item in items {
                match &item.kind {
                    InlineKind::Styled { name, children } => {
                        inline(children, p, &style.overlay(&p.styles[name]), missing)
                    }
                    InlineKind::Text { .. } => {
                        if let Some(key) = &style.font {
                            if let Err(field) = p.fonts[key].face(style) {
                                missing.insert(format!("fonts.{key}.{field}"));
                            }
                        }
                    }
                    InlineKind::HardLineBreak => {}
                }
            }
        }
        fn blocks(items: &[Block], p: &Profile, style: &Style, missing: &mut BTreeSet<String>) {
            for item in items {
                match &item.kind {
                    BlockKind::Styled { name, children } => {
                        blocks(children, p, &style.overlay(&p.styles[name]), missing)
                    }
                    BlockKind::Paragraph(items) => inline(items, p, style, missing),
                    _ => {}
                }
            }
        }
        let mut missing = BTreeSet::new();
        let body = Style {
            font: profile.body.font.clone(),
            ..Style::default()
        };
        for scene in self.scenes.values().chain(&self.dedication) {
            blocks(&scene.blocks, profile, &body, &mut missing);
        }
        missing
    }
}
