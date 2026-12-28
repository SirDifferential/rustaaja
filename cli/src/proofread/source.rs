use super::{Options, Result};
use crate::{
    markup::{self, Block, BlockKind, Inline, InlineKind},
    project::Project,
};
use serde::Serialize;
use std::collections::{BTreeSet, HashSet};

#[derive(Serialize)]
pub struct Input {
    pub path: String,
    pub registered: bool,
}

pub fn select(project: &Project, opts: &Options) -> Result<Vec<Input>> {
    let mut files = vec![];
    let mut seen = HashSet::new();
    let mut chapters = HashSet::new();
    let mut add = |parent: &str, ch: &crate::project::Chapter, enabled: bool| -> Result<()> {
        let directory = format!("{parent}/{}", ch.directory);
        chapters.insert(directory.clone());
        for scene in &ch.scenes {
            let name = scene.fields().0;
            let path = format!("{directory}/{name}");
            if name.contains('/')
                || ch.directory.contains('/')
                || !name.ends_with(".txt")
                || !seen.insert(path.clone())
            {
                return Err("Invalid or duplicate registration".into());
            }
            if !opts.active_only || (enabled && ch.enabled && scene.enabled()) {
                files.push(Input {
                    path,
                    registered: true,
                });
            }
        }
        Ok(())
    };
    for part in &project.structure.parts {
        if part.directory.contains('/') {
            return Err("Invalid part directory".into());
        }
        for ch in &part.chapters {
            add(&format!("manuscript/{}", part.directory), ch, part.enabled)?;
        }
    }
    if opts.backmatter {
        for ch in &project.structure.backmatter {
            add("backmatter", ch, true)?;
        }
    }
    if !opts.active_only {
        let mut pending = vec!["manuscript".to_string()];
        if opts.backmatter {
            pending.push("backmatter".into());
        }
        let mut extra = BTreeSet::new();
        while let Some(dir) = pending.pop() {
            let entries = project
                .root
                .folder(&dir)
                .and_then(|d| d.entries())
                .map_err(|e| format!("{dir}: {}", e.message))?;
            for (name, kind) in entries {
                let path = format!("{dir}/{name}");
                if kind.is_dir() {
                    pending.push(path);
                } else if kind.is_file() && name.ends_with(".txt") && !seen.contains(&path) {
                    extra.insert(path);
                }
            }
        }
        files.extend(extra.into_iter().map(|path| Input {
            path,
            registered: false,
        }));
    }
    if opts.dedication {
        files.push(Input {
            path: "dedication.txt".into(),
            registered: true,
        });
    }
    for path in &opts.scene {
        if !files.iter().any(|f| f.path == *path) {
            return Err(format!("Scene outside selected scope: {path}"));
        }
    }
    for path in &opts.chapter {
        if !chapters.contains(path) {
            return Err(format!("Unknown chapter: {path}"));
        }
    }
    files.retain(|f| {
        (opts.scene.is_empty() || opts.scene.contains(&f.path))
            && (opts.chapter.is_empty()
                || opts
                    .chapter
                    .iter()
                    .any(|c| f.path.rsplit_once('/').is_some_and(|(dir, _)| dir == c)))
    });
    if files.is_empty() {
        return Err("No scenes selected".into());
    }
    Ok(files)
}

// Each visible byte owns a source byte interval. Spaces may represent a whole
// CRLF or whitespace run. Gaps between intervals are hidden style tags.
#[derive(Default)]
pub struct Paragraph {
    pub text: String,
    offsets: Vec<(usize, usize)>,
}

impl Paragraph {
    fn append(&mut self, items: &[Inline]) {
        for item in items {
            let start = item.span.start_byte;
            let end = item.span.end_byte;
            let text = match &item.kind {
                InlineKind::Styled { children, .. } => {
                    self.append(children);
                    continue;
                }
                InlineKind::Text { text, .. } => text.as_str(),
                InlineKind::HardLineBreak => "\n",
            };
            self.text.push_str(text);
            for i in 0..text.len() {
                self.offsets.push((
                    if i == 0 { start } else { end - text.len() + i },
                    end - text.len() + i + 1,
                ));
            }
        }
    }

    pub fn locate(&self, source: &str, quote: &str) -> Option<(usize, usize, usize, usize)> {
        if quote.trim().is_empty() || quote.len() > 256 {
            return None;
        }
        let index = self.text.find(quote)?;
        if self.text[index + self.text[index..].chars().next()?.len_utf8()..].contains(quote) {
            return None;
        }
        let start = self.offsets[index].0;
        let end = self.offsets[index + quote.len() - 1].1;
        let prefix = &source[..start];
        let line = prefix.matches('\n').count() + 1;
        let column = prefix.rsplit('\n').next()?.chars().count() + 1;
        Some((line, column, start, end))
    }
    pub fn sentences(&self) -> impl Iterator<Item = &str> {
        let mut rest = self.text.trim();
        std::iter::from_fn(move || {
            if rest.is_empty() {
                return None;
            }
            let boundary = rest
                .match_indices(char::is_whitespace)
                .find(|(i, _)| {
                    let s = &rest[..*i];
                    s.ends_with(['.', '!', '?']) || s.ends_with(".”")
                })
                .map_or(rest.len(), |(i, _)| i);
            let (sentence, next) = rest.split_at(boundary);
            rest = next.trim_start();
            Some(sentence)
        })
    }
}

fn collect(blocks: &[Block], out: &mut Vec<Paragraph>) {
    for block in blocks {
        match &block.kind {
            BlockKind::Paragraph(items) => {
                let mut p = Paragraph::default();
                p.append(items);
                if !p.text.trim().is_empty() {
                    out.push(p);
                }
            }
            BlockKind::Styled { children, .. } => collect(children, out),
            BlockKind::Image(_) | BlockKind::PageBreak => {}
        }
    }
}

pub struct Document {
    pub raw: String,
    pub paragraphs: Vec<Paragraph>,
    pub revision: String,
}

impl Document {
    pub fn read(project: &Project, path: &str) -> Result<Self> {
        let raw = project.root.text(path).map_err(|e| e.message)?;
        let parsed = markup::parse(path, raw.as_bytes(), &project.registry);
        let scene = parsed
            .scene
            .ok_or_else(|| "Invalid manuscript markup".to_string())?;
        let mut paragraphs = vec![];
        collect(&scene.blocks, &mut paragraphs);
        let revision = crate::stage::digest(&raw).map_err(|e| e.message)?;
        Ok(Self {
            raw,
            paragraphs,
            revision,
        })
    }

    pub fn windows(&self) -> Vec<Vec<(usize, &str)>> {
        let sentences: Vec<_> = self
            .paragraphs
            .iter()
            .enumerate()
            .flat_map(|(i, p)| p.sentences().map(move |s| (i, s)))
            .collect();
        let mut total = 0;
        let ends: Vec<_> = sentences
            .iter()
            .map(|(_, s)| {
                total += s.split_whitespace().count();
                total
            })
            .collect();
        let count = ((total + 250) / 500).max(1).min(sentences.len());
        let mut start = 0;
        let mut windows = vec![];
        for k in 1..=count {
            let target = k * total;
            let right = ends.partition_point(|n| n * count < target);
            let cut =
                if right > 0 && target - ends[right - 1] * count <= ends[right] * count - target {
                    right
                } else {
                    right + 1
                };
            if cut > start {
                windows.push(sentences[start..cut].to_vec());
                start = cut;
            }
        }
        windows
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn paragraph(text: &str) -> Paragraph {
        Paragraph {
            text: text.into(),
            offsets: (0..text.len()).map(|i| (i, i + 1)).collect(),
        }
    }

    #[test]
    fn balanced_windows_keep_every_unit_and_paragraph_id() {
        let doc = Document {
            raw: String::new(),
            revision: String::new(),
            paragraphs: vec![paragraph(&"α. ".repeat(600)), paragraph(&"β. ".repeat(400))],
        };
        let windows = doc.windows();
        assert_eq!(windows.len(), 2);
        assert_eq!(windows[0].len(), 500);
        assert_eq!(windows[1].len(), 500);
        assert_eq!(windows[1][99], (0, "α."));
        assert_eq!(windows[1][100], (1, "β."));
        assert_eq!(
            paragraph("“α!” β. “γ.” δ").sentences().collect::<Vec<_>>(),
            ["“α!” β.", "“γ.”", "δ"]
        );
    }

    #[test]
    fn overlapping_or_repeated_evidence_is_ambiguous() {
        let p = paragraph("ααα β β");
        for ambiguous in ["αα", "β", " ", ""] {
            assert!(p.locate(&p.text, ambiguous).is_none());
        }
        assert_eq!(p.locate(&p.text, "β β"), Some((1, 5, 7, 12)));
    }
}
