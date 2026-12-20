//! Backend-neutral document planning. Always validate before filtering.
mod heading;
mod selection;
pub mod stats;
mod text;
use crate::{
    Diagnostic,
    project::{
        Book, Chapter, Inventory, Manuscript, Project, Separator, issue,
        profile::{Profile, SeparatorKind, Start},
    },
};
pub use selection::{Ranges, Selection};
use std::collections::{BTreeSet, HashSet};
use std::fmt::Write;
pub use text::{Block, Content, Context, Origin, Run};
use text::{Flow, Resolver};

#[derive(Debug)]
pub struct ResolvedDocument {
    pub book: Book,
    pub profile: Profile,
    pub partial: bool,
    pub front: Vec<Front>,
    pub dedication: Option<Scene>,
    pub sections: Vec<Section>,
    /// Always present for navigation, independent of visible contents.
    pub toc: Vec<Entry>,
    pub assets: BTreeSet<String>,
}

#[derive(Debug, PartialEq, Eq)]
pub enum Front {
    Cover(String),
    HalfTitle,
    Title,
    Copyright,
    Dedication,
    Contents,
}

#[derive(Debug, PartialEq, Eq, Clone, Copy)]
pub enum Kind {
    Part,
    Chapter,
    Backmatter,
}

#[derive(Debug)]
pub struct Section {
    pub kind: Kind,
    pub path: String,
    pub number: Option<usize>,
    pub start: Start,
    /// Render once, before the first scene, including illustration-only chapters.
    pub heading: Entry,
    pub scenes: Vec<Scene>,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Entry {
    pub id: String,
    pub label: String,
    pub depth: usize,
}

#[derive(Debug)]
pub struct Scene {
    pub path: String,
    pub blocks: Vec<Block>,
    pub separator_after: Option<SeparatorKind>,
}

fn entry(path: &str, label: String, depth: usize) -> Entry {
    // Injective for all UTF-8 paths, with an XML-safe leading letter.
    let mut id = String::from("n-");
    for byte in path.bytes() {
        write!(id, "{byte:02x}").unwrap()
    }
    Entry { id, label, depth }
}

fn separator(prev: Separator, default: SeparatorKind) -> Option<SeparatorKind> {
    match prev {
        Separator::None => None,
        Separator::Default => Some(default),
        Separator::Image => Some(SeparatorKind::Image),
        Separator::Rule => Some(SeparatorKind::Rule),
        Separator::Space => Some(SeparatorKind::Space),
    }
}

fn scenes(
    ch: &Chapter,
    path: &str,
    book: &Manuscript,
    selected: &HashSet<&str>,
    resolver: &mut Resolver,
) -> Vec<Scene> {
    let mut flow = Flow::default();
    let mut scenes: Vec<Scene> = vec![];
    let mut previous = Separator::Default;
    let settings = &resolver.profile.scene_separator;
    for source in &ch.scenes {
        let (file, after) = source.fields();
        let path = format!("{path}/{file}");
        if !selected.contains(path.as_str()) {
            previous = Separator::Default;
            continue;
        }
        let blocks = resolver.scene(&book.scenes[&path], &mut flow);
        if blocks.is_empty() {
            previous = Separator::Default;
            continue;
        }
        if let Some(last) = scenes.last_mut() {
            last.separator_after = separator(previous, settings.kind.unwrap());
            if last.separator_after == Some(SeparatorKind::Image) {
                resolver.assets.insert(settings.image.clone().unwrap());
            }
        }
        scenes.push(Scene {
            path,
            blocks,
            separator_after: None,
        });
        previous = after;
    }
    scenes
}

/// A single complete, validated source snapshot for one or more targets.
pub struct Source<'a> {
    project: &'a Project,
    inventory: Inventory,
    manuscript: Manuscript,
    pub warnings: Vec<Diagnostic>,
}

impl<'a> Source<'a> {
    pub fn read(project: &'a Project) -> Result<Self, Vec<Diagnostic>> {
        let parsed = project.parse_manuscript().map_err(|d| vec![*d])?;
        let Some(manuscript) = parsed.manuscript else {
            return Err(parsed.diagnostics);
        };
        Ok(Self {
            project,
            inventory: parsed.inventory,
            manuscript,
            warnings: parsed.diagnostics,
        })
    }
    pub fn inventory(&self) -> &Inventory {
        &self.inventory
    }
    pub fn compile(
        &self,
        name: &str,
        selection: &Selection,
    ) -> Result<ResolvedDocument, Vec<Diagnostic>> {
        let profile =
            self.project
                .checked_profile(&self.inventory, Some(&self.manuscript), name)?;
        let selected = selection.scenes(&self.inventory).map_err(|d| vec![*d])?;
        let partial = !matches!(selection, Selection::Full);
        let mut resolver = Resolver::new(&profile);
        let mut front = vec![];
        let mut dedication = None;
        if !partial {
            if let Some(image) = profile.cover.as_ref().and_then(|c| c.image.as_ref()) {
                resolver.assets.insert(image.clone());
                front.push(Front::Cover(image.clone()));
            }
            let f = &profile.frontmatter;
            if f.half_title == Some(true) {
                front.push(Front::HalfTitle)
            }
            if f.title_page == Some(true) {
                front.push(Front::Title)
            }
            if f.copyright == Some(true) {
                front.push(Front::Copyright)
            }
            if let Some(s) = self
                .manuscript
                .dedication
                .as_ref()
                .filter(|_| f.dedication == Some(true))
            {
                dedication = Some(Scene {
                    path: s.path.clone(),
                    blocks: resolver.scene(s, &mut Flow::default()),
                    separator_after: None,
                });
                front.push(Front::Dedication)
            }
            if f.table_of_contents == Some(true) {
                front.push(Front::Contents)
            }
        }
        let structure = &self.project.structure;
        let show_parts = !partial && structure.show_part_headings();
        let mut chapters = structure
            .parts
            .iter()
            .flat_map(|p| &p.chapters)
            .chain(&structure.backmatter);
        let mut sections = vec![];
        for node in &self.inventory.nodes {
            let path = &node.path;
            match node.kind {
                "part" if show_parts => sections.push(Section {
                    kind: Kind::Part,
                    path: path.clone(),
                    number: None,
                    start: profile
                        .parts
                        .as_ref()
                        .and_then(|p| p.start_on)
                        .unwrap_or(Start::NextPage),
                    heading: entry(path, node.label.clone(), 0),
                    scenes: vec![],
                }),
                "chapter" | "backmatter" => {
                    let ch = chapters.next().unwrap();
                    let scenes = scenes(ch, path, &self.manuscript, &selected, &mut resolver);
                    if scenes.is_empty() && partial {
                        continue;
                    }
                    let back = node.kind == "backmatter";
                    let label = heading::label(&profile.headings, node.number, ch.title.as_deref());
                    sections.push(Section {
                        kind: if back {
                            Kind::Backmatter
                        } else {
                            Kind::Chapter
                        },
                        path: path.clone(),
                        number: node.number,
                        start: profile
                            .chapters
                            .as_ref()
                            .and_then(|p| p.start_on)
                            .unwrap_or(Start::NextPage),
                        heading: entry(path, label, usize::from(show_parts && !back)),
                        scenes,
                    })
                }
                _ => {}
            }
        }
        if !sections.iter().any(|s| !s.scenes.is_empty()) {
            return Err(vec![*issue(
                "E0305",
                "",
                "no renderable content in selection",
            )]);
        }
        let toc = sections.iter().map(|s| s.heading.clone()).collect();
        let assets = resolver.assets;
        Ok(ResolvedDocument {
            book: self.project.book.clone(),
            profile,
            partial,
            front,
            dedication,
            sections,
            toc,
            assets,
        })
    }
}
