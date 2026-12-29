//! Optional local spelling hints for the verifier. These never decide a verdict.
use super::{Project, rules};
use std::{collections::BTreeSet, io::Read};

const PATH: &str = ".rustaaja-gui/dictionary.txt";
const MAX_BYTES: u64 = 8 * 1024 * 1024;

#[derive(Default, serde::Serialize)]
pub(super) struct Vocabulary(BTreeSet<String>);

fn key(word: &str) -> String {
    word.to_lowercase().replace('’', "'")
}

impl Vocabulary {
    pub fn load(project: &Project) -> Self {
        Self::read(project).unwrap_or_else(|| {
            eprintln!("Warning: cannot use {PATH}. Continuing without spelling hints.");
            Self::default()
        })
    }

    fn read(project: &Project) -> Option<Self> {
        let root = &project.root;
        if !root.exists(".rustaaja-gui").ok()? || !root.exists(PATH).ok()? {
            return Some(Self::default());
        }
        let mut text = String::new();
        root.open(PATH)
            .ok()?
            .take(MAX_BYTES + 1)
            .read_to_string(&mut text)
            .ok()?;
        if text.len() as u64 > MAX_BYTES {
            return None;
        }
        let mut words = BTreeSet::new();
        for word in text.lines().filter(|s| !s.is_empty()) {
            if word.encode_utf16().count() > 100
                || word.chars().any(|c| c.is_control() || c.is_whitespace())
            {
                return None;
            }
            words.insert(key(word));
        }
        Some(Self(words))
    }

    // Only copy whole words from the target itself, never arbitrary dictionary
    // contents. Reserve room for the original passage and the answer.
    pub fn hints(&self, target: &str) -> String {
        if self.0.is_empty() {
            return String::new();
        }
        let mut seen = BTreeSet::new();
        let mut matched = Vec::new();
        let mut remaining = 128;
        for range in rules::words(target) {
            let word = &target[range];
            let normalized = key(word);
            let (word, spelling) = if let Some(spelling) = self.0.get(&normalized) {
                (word, spelling)
            } else if let Some(base) = normalized.strip_suffix("'s").and_then(|b| self.0.get(b)) {
                let (word, _) = word.rsplit_once(['’', '\'']).unwrap();
                (word, base)
            } else {
                continue;
            };
            if word.len() > remaining || !seen.insert(spelling) {
                continue;
            }
            remaining -= word.len();
            matched.push(word);
            if matched.len() == 8 {
                break;
            }
        }
        if matched.is_empty() {
            return String::new();
        }
        format!(
            "Accepted spellings only (still check grammar and possessives): {}\n",
            matched.join(", ")
        )
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn only_target_words_are_hints() {
        let words = Vocabulary(["Aurochs", "Ti’Amtum", "Sul", "Hidden"].map(key).into());
        assert_eq!(words.hints("Sulfur"), "");
        assert!(
            words
                .hints("Aurochs's Ti'Amtum Sul SUL")
                .ends_with("Aurochs, Ti'Amtum, Sul\n")
        );
    }
}
