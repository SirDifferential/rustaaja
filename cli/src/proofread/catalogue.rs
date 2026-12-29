pub fn instruction(pass: &str) -> Result<&'static str, &'static str> {
    Ok(match pass {
        "repeated-article" => "Adjacent duplicate articles, excluding deliberate repetition.",
        "repeated-word" => {
            "Unintended adjacent word repetition except articles. Allow grammatical repeats."
        }
        "split-article" => "Two articles governing one noun with a modifier between them.",
        "conflicting-verbs" => {
            "Competing main verbs left in one slot. Allow auxiliaries and coordination."
        }
        "missing-be" => "Missing forms of the verb be.",
        "missing-predicate" => "A subject missing its predicate. Allow intentional fragments.",
        "missing-modifier" => "A missing qualifier in a fixed expression, supported by context.",
        "missing-possessive-determiner" => {
            "A missing possessive determiner before a body part where context requires it."
        }
        "missing-possessive-mark" => "A possessive name ending in s missing its apostrophe.",
        "possessive-style" => {
            "House style requires only an apostrophe after a possessive name ending in s. Flag added s."
        }
        "missing-word" => {
            "Other missing words except forms of be, modifiers, possessives or entire predicates."
        }
        "incomplete-sentence" => {
            "An accidentally unfinished sentence ending. Allow intentional interruptions."
        }
        "redundant-preposition" => {
            "A superfluous preposition, including in coordinated complements."
        }
        "preposition-choice" => "A wrong preposition for the intended action or location.",
        "agreement" => "Subject-verb or number disagreement.",
        "tense" => "Unintended tense changes. Allow deliberate shifts and quotations.",
        "punctuation" => {
            "Missing or misplaced commas, sentence stops or clause separators. Never check quotation mark balance. Adjacent sentences may share dialogue."
        }
        "wrong-word" => {
            "An accidental real-word typo that breaks the local meaning or grammar. Exclude unusual style, names, and intentional fragments."
        }
        _ => return Err("Unknown evaluation pass"),
    })
}

pub const GROUPS: &[&[&str]] = &[
    &[
        "repeated-article",
        "repeated-word",
        "split-article",
        "conflicting-verbs",
    ],
    &[
        "missing-be",
        "missing-predicate",
        "missing-modifier",
        "missing-possessive-determiner",
        "missing-word",
        "incomplete-sentence",
    ],
    &["redundant-preposition", "preposition-choice", "wrong-word"],
    &["agreement", "tense"],
    &["missing-possessive-mark", "possessive-style"],
    &["punctuation"],
];
