use crate::project::{Inventory, Result, issue};
use std::collections::{HashMap, HashSet};

#[derive(Debug, Clone)]
pub struct Ranges(Vec<(usize, usize)>);
impl std::str::FromStr for Ranges {
    type Err = &'static str;
    fn from_str(value: &str) -> std::result::Result<Self, Self::Err> {
        fn number(s: &str) -> Option<usize> {
            if !s.bytes().all(|b| b.is_ascii_digit()) {
                return None;
            }
            s.parse().ok().filter(|n| *n > 0)
        }
        let mut ranges = vec![];
        for item in value.split(',') {
            let (first, last) = item.split_once('-').unwrap_or((item, item));
            match (number(first), number(last)) {
                (Some(a), Some(b)) if a <= b => ranges.push((a, b)),
                _ => {
                    return Err(
                        "expected positive chapter numbers or ascending ranges, e.g. 1,3,7-10",
                    );
                }
            }
        }
        Ok(Self(ranges))
    }
}

#[derive(Debug, Default)]
pub enum Selection {
    #[default]
    Full,
    Numbers(Ranges),
    Parts(Vec<String>),
    Chapters(Vec<String>),
    Scenes(Vec<String>),
}

impl Selection {
    pub(super) fn scenes<'a>(&self, inv: &'a Inventory) -> Result<HashSet<&'a str>> {
        let bad = |s: String| issue("E0401", "", s);
        let (kind, paths) = match self {
            Self::Full => {
                return Ok(inv
                    .active_nodes()
                    .filter(|n| n.kind == "scene")
                    .map(|n| n.path.as_str())
                    .collect());
            }
            Self::Parts(v) => ("part", v),
            Self::Chapters(v) => ("chapter", v),
            Self::Scenes(v) => ("scene", v),
            Self::Numbers(ranges) => {
                let indices: HashMap<_, _> = inv
                    .active_nodes()
                    .enumerate()
                    .filter_map(|(i, n)| n.number.map(|num| (num, i)))
                    .collect();
                let index = |num| {
                    indices
                        .get(&num)
                        .copied()
                        .ok_or_else(|| bad(format!("unknown chapter number {num}")))
                };
                // Compare positions in manifest order so named chapters between
                // endpoints survive. Never expand user-supplied numeric ranges.
                let mut intervals = vec![];
                for &(a, b) in &ranges.0 {
                    intervals.push((index(a)?, index(b)?))
                }
                intervals.sort_unstable();
                let mut ranges = intervals.into_iter().peekable();
                let mut end = None;
                let mut include = false;
                let mut scenes = HashSet::new();
                for (i, node) in inv.active_nodes().enumerate() {
                    while ranges.peek().is_some_and(|&(a, _)| a == i) {
                        end = end.max(Some(ranges.next().unwrap().1));
                    }
                    match node.kind {
                        "chapter" | "backmatter" => include = end.is_some_and(|last| i <= last),
                        "scene" if include => {
                            scenes.insert(node.path.as_str());
                        }
                        _ => {}
                    }
                }
                return Ok(scenes);
            }
        };
        let valid: HashSet<_> = inv
            .active_nodes()
            .filter(|n| n.kind == kind && n.path.starts_with("manuscript/"))
            .map(|n| n.path.as_str())
            .collect();
        for path in paths {
            if !valid.contains(path.as_str()) {
                if inv
                    .nodes
                    .iter()
                    .any(|n| n.path == *path && !n.effective_enabled)
                {
                    return Err(bad(format!("disabled {kind} path {path:?}")));
                }
                return Err(bad(format!("unknown narrative {kind} path {path:?}")));
            }
        }
        if paths.is_empty() {
            return Err(bad("empty selection".into()));
        }
        let wanted: HashSet<_> = paths.iter().map(String::as_str).collect();
        Ok(inv
            .active_nodes()
            .filter(|n| {
                if n.kind != "scene" {
                    return false;
                }
                let chapter = n.parent.as_deref().unwrap();
                let path = match kind {
                    "part" => chapter.rsplit_once('/').unwrap().0,
                    "chapter" => chapter,
                    _ => &n.path,
                };
                wanted.contains(path)
            })
            .map(|n| n.path.as_str())
            .collect())
    }
}
