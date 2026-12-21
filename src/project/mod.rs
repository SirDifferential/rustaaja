//! Schema 1 project structure, independent of presentation and scene parsing.
mod fs;
mod load;
mod manuscript;
pub use load::{Book, Project};
pub use manuscript::{Manuscript, Validation};
pub mod profile;
use crate::{Diagnostic, Severity};
pub(crate) use fs::Dir;
use fs::component;
pub use fs::init;
use serde::{Deserialize, Serialize};
use std::collections::HashSet;

pub type Result<T> = std::result::Result<T, Box<Diagnostic>>;

pub(crate) fn issue(code: &'static str, file: &str, message: impl Into<String>) -> Box<Diagnostic> {
    Box::new(Diagnostic {
        code,
        file: (!file.is_empty()).then(|| file.to_owned()),
        message: message.into(),
        severity: Severity::Error,
        span: None,
        related: vec![],
    })
}

#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct Structure {
    #[serde(default)]
    pub parts: Vec<Part>,
    #[serde(default)]
    pub backmatter: Vec<Chapter>,
}

#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct Part {
    pub directory: String,
    pub title: String,
    #[serde(default)]
    pub chapters: Vec<Chapter>,
}

#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct Chapter {
    pub directory: String,
    pub title: Option<String>,
    pub numbered: Option<bool>,
    #[serde(default)]
    pub scenes: Vec<Scene>,
}

#[derive(Debug, Deserialize)]
#[serde(untagged, deny_unknown_fields)]
pub enum Scene {
    File(String),
    Detailed {
        file: String,
        #[serde(default)]
        separator_after: Separator,
    },
}

#[derive(Clone, Copy, Debug, Default, Deserialize, PartialEq, Eq)]
#[serde(rename_all = "lowercase")]
pub enum Separator {
    #[default]
    Default,
    None,
    Rule,
    Space,
    Image,
}

impl Scene {
    pub fn fields(&self) -> (&str, Separator) {
        match self {
            Self::File(name) => (name, Separator::Default),
            Self::Detailed {
                file,
                separator_after,
            } => (file, *separator_after),
        }
    }
}

#[derive(Debug, Serialize)]
pub struct Node {
    pub path: String,
    pub parent: Option<String>,
    pub kind: &'static str,
    pub label: String,
    pub number: Option<usize>,
}

#[derive(Debug, Serialize)]
pub struct Excluded {
    pub path: String,
    pub kind: &'static str,
}

#[derive(Debug, Default)]
pub struct Inventory {
    pub nodes: Vec<Node>,
    pub excluded: Vec<Excluded>,
    pub warnings: Vec<Diagnostic>,
    pub needs_separator_image: bool,
    registered: HashSet<String>,
    number: usize,
}

fn required(ok: bool, what: &str) -> Result<()> {
    if !ok {
        return Err(issue(
            "E0105",
            "structure.toml",
            format!("required {what} cannot be empty"),
        ));
    }
    Ok(())
}

#[derive(Clone, Copy, PartialEq)]
enum Inspection {
    Tree,
    Text,
    // The parser opens each active file itself to accumulate per-scene errors.
    Parse,
}

impl From<bool> for Inspection {
    fn from(validate: bool) -> Self {
        if validate { Self::Text } else { Self::Tree }
    }
}

impl Inventory {
    fn register(&mut self, parent: &str, name: &str) -> Result<String> {
        if !component(name) {
            return Err(issue(
                "E0106",
                "structure.toml",
                format!("invalid path component {name:?}"),
            ));
        }
        let path = format!("{parent}/{name}");
        if !self.registered.insert(path.clone()) {
            return Err(issue("E0104", &path, "duplicate registration"));
        }
        Ok(path)
    }

    fn chapter(&mut self, root: &Dir, parent: &str, ch: &Chapter, mode: Inspection) -> Result<()> {
        let back = parent == "backmatter";
        let numbered = ch.numbered.unwrap_or(ch.title.is_none());
        let title = ch.title.as_deref();
        if title.is_some_and(|s| s.trim().is_empty())
            || (!numbered && title.is_none())
            || (back && numbered)
        {
            return Err(issue(
                "E0101",
                "structure.toml",
                "invalid chapter title or numbering",
            ));
        }
        let path = self.register(parent, &ch.directory)?;
        required(!ch.scenes.is_empty(), &format!("scenes in {path}"))?;
        root.folder(&path)?;
        let number = numbered.then(|| {
            self.number += 1;
            self.number
        });
        let label = match (number, title) {
            (Some(n), Some(t)) => format!("Chapter {n} — {t}"),
            (Some(n), None) => format!("Chapter {n}"),
            (None, t) => t.unwrap_or_default().into(),
        };
        self.nodes.push(Node {
            path: path.clone(),
            parent: (!back).then(|| parent.to_owned()),
            kind: if back { "backmatter" } else { "chapter" },
            label,
            number,
        });
        let mut empty = mode == Inspection::Text;
        for scene in &ch.scenes {
            let (file, separator) = scene.fields();
            self.needs_separator_image |= separator == Separator::Image;
            let scene_path = self.register(&path, file)?;
            if !file.ends_with(".txt") {
                return Err(issue(
                    "E0103",
                    &scene_path,
                    "scene filename must end in .txt",
                ));
            }
            if mode == Inspection::Text {
                if root.text(&scene_path)?.trim().is_empty() {
                    self.warn("W0101", &scene_path, "empty scene");
                } else {
                    empty = false;
                }
            } else if mode == Inspection::Tree {
                root.open(&scene_path)?;
            }
            self.nodes.push(Node {
                path: scene_path,
                parent: Some(path.clone()),
                kind: "scene",
                label: file.into(),
                number: None,
            });
        }
        if empty {
            self.warn("W0102", &path, "chapter contains only empty scenes");
        }
        Ok(())
    }

    fn warn(&mut self, code: &'static str, path: &str, msg: &str) {
        let mut d = issue(code, path, msg);
        d.severity = Severity::Warning;
        self.warnings.push(*d);
    }

    fn scan(&mut self, root: &Dir) -> Result<()> {
        let mut todo = vec!["manuscript".to_owned()];
        if root.exists("backmatter")? {
            todo.push("backmatter".into());
        }
        while let Some(parent) = todo.pop() {
            for (name, entry) in root.folder(&parent)?.entries()? {
                let path = format!("{parent}/{name}");
                // Registered files are opened with no-follow checks in manifest
                // order, so a bad scene link cannot mask other scene errors.
                if !self.registered.contains(&path) {
                    if !entry.is_dir() && !entry.is_file() {
                        return Err(issue(
                            "E0106",
                            &path,
                            "expected ordinary files and directories",
                        ));
                    }
                    let kind = if entry.is_dir() {
                        if parent == "manuscript" {
                            "part"
                        } else {
                            "chapter"
                        }
                    } else if name.ends_with(".txt") && !name.starts_with('.') {
                        "scene"
                    } else {
                        "file"
                    };
                    self.excluded.push(Excluded {
                        path: path.clone(),
                        kind,
                    });
                }
                if entry.is_dir() {
                    todo.push(path);
                }
            }
        }
        self.excluded.sort_by(|a, b| a.path.cmp(&b.path));
        Ok(())
    }
}

fn inventory(root: &Dir, structure: &Structure, mode: Inspection) -> Result<Inventory> {
    let mut inv = Inventory::default();
    required(!structure.parts.is_empty(), "parts")?;
    for part in &structure.parts {
        required(!part.title.trim().is_empty(), "part title")?;
        let path = inv.register("manuscript", &part.directory)?;
        required(!part.chapters.is_empty(), &format!("chapters in {path}"))?;
        root.folder(&path)?;
        inv.nodes.push(Node {
            path: path.clone(),
            parent: None,
            kind: "part",
            label: part.title.clone(),
            number: None,
        });
        for ch in &part.chapters {
            inv.chapter(root, &path, ch, mode)?;
        }
    }
    for ch in &structure.backmatter {
        inv.chapter(root, "backmatter", ch, mode)?;
    }
    inv.scan(root)?;
    Ok(inv)
}

impl Structure {
    /// The structural tree always retains parts, even when the sole heading is suppressed.
    pub fn show_part_headings(&self) -> bool {
        self.parts.len() > 1
    }

    /// Check a decoded manifest against a project without following links.
    pub fn inspect(&self, start: &std::path::Path, validate: bool) -> Result<Inventory> {
        self.inspect_root(&Dir::discover(start)?, validate.into())
    }

    fn inspect_root(&self, root: &Dir, mode: Inspection) -> Result<Inventory> {
        for name in [
            "assets",
            "assets/images",
            "assets/fonts",
            "build",
            "export-profiles",
        ] {
            if name.starts_with("assets/") && !root.exists("assets")? {
                continue;
            }
            if root.exists(name)? {
                root.folder(name)?;
            }
        }
        root.open("book.toml")?;
        if mode != Inspection::Parse && root.exists("dedication.txt")? {
            if mode == Inspection::Text {
                root.text("dedication.txt")?;
            } else {
                root.open("dedication.txt")?;
            }
        }
        inventory(root, self, mode)
    }
}
