//! Count logical paragraphs before applying any presentation transforms.
use crate::{
    markup::{Block, BlockKind, Inline, InlineKind},
    project::{Inventory, Manuscript},
};
use serde::Serialize;

#[derive(Clone, Copy, PartialEq)]
pub enum Detail {
    Summary,
    Chapter,
    Scene,
}

#[derive(Serialize, Debug)]
pub struct Row<'a> {
    pub path: Option<&'a str>,
    pub kind: &'static str,
    pub words: usize,
}

#[link(name = "libunistring.so.5", kind = "dylib", modifiers = "+verbatim")]
unsafe extern "C" {
    fn u8_wordbreaks(s: *const u8, n: usize, p: *mut u8);
}

fn words(text: &str) -> usize {
    if text.is_empty() {
        return 0;
    }
    let mut breaks = vec![0; text.len()];
    // SAFETY: libunistring reads n valid UTF-8 bytes and writes n boundary
    // flags. Both buffers are live, disjoint and exactly n bytes long.
    unsafe { u8_wordbreaks(text.as_ptr(), text.len(), breaks.as_mut_ptr()) };
    let mut counted = false;
    let mut count = 0;
    for (i, c) in text.char_indices() {
        if breaks[i] != 0 {
            counted = false
        }
        if !counted && c.is_alphanumeric() {
            counted = true;
            count += 1;
        }
    }
    count
}

fn join(nodes: &[Inline], text: &mut String) {
    for item in nodes {
        match &item.kind {
            InlineKind::Text { text: t, .. } => text.push_str(t),
            InlineKind::HardLineBreak => text.push(' '),
            InlineKind::Styled { children, .. } => join(children, text),
        }
    }
}

fn count(blocks: &[Block]) -> usize {
    blocks
        .iter()
        .map(|b| match &b.kind {
            BlockKind::Paragraph(nodes) => {
                let mut text = String::new();
                join(nodes, &mut text);
                words(&text)
            }
            BlockKind::Styled { children, .. } => count(children),
            _ => 0,
        })
        .sum()
}

pub fn rows<'a>(inv: &'a Inventory, book: &'a Manuscript, detail: Detail) -> Vec<Row<'a>> {
    let mut rows: Vec<Row> = vec![];
    let (mut manuscript, mut backmatter) = (0, 0);
    for node in inv.active_nodes() {
        match node.kind {
            "chapter" | "backmatter" if detail == Detail::Chapter => rows.push(Row {
                kind: "chapter",
                path: Some(&node.path),
                words: 0,
            }),
            "scene" => {
                let words = count(&book.scenes[&node.path].blocks);
                if node.path.starts_with("manuscript/") {
                    manuscript += words
                } else {
                    backmatter += words
                }
                match detail {
                    Detail::Scene => rows.push(Row {
                        kind: "scene",
                        path: Some(&node.path),
                        words,
                    }),
                    Detail::Chapter => rows.last_mut().unwrap().words += words,
                    Detail::Summary => {}
                }
            }
            _ => {}
        }
    }
    let dedication = book.dedication.as_ref().map_or(0, |s| count(&s.blocks));
    for (kind, path, words) in [
        ("manuscript", None, manuscript),
        (
            "dedication",
            book.dedication.as_ref().map(|s| s.path.as_str()),
            dedication,
        ),
        ("backmatter", None, backmatter),
        ("total", None, manuscript + dedication + backmatter),
    ] {
        rows.push(Row { kind, path, words })
    }
    rows
}

#[test]
fn unicode_boundaries() {
    assert_eq!(
        words("can't l’été café e\u{301}lan\u{a0}αβγ 12.34 ███ ... 👋"),
        6
    );
}
