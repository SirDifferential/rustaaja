use super::{
    Options, Project, Result, Status,
    source::{self, Document, Paragraph},
};
use serde::Serialize;
use std::{ops::Range, path::Path};

#[derive(Serialize, Clone, Copy, PartialEq, Debug)]
#[serde(rename_all = "lowercase")]
enum Confidence {
    Likely,
    Review,
}
use Confidence::*;

#[derive(Serialize, Debug)]
struct Finding {
    rule: &'static str,
    confidence: Confidence,
    line: usize,
    column: usize,
    start_byte: usize,
    end_byte: usize,
    quote: String,
}

#[derive(Serialize)]
struct Scene {
    path: String,
    registered: bool,
    revision: Option<String>,
    findings: Vec<Finding>,
    error: Option<String>,
}

fn finding(
    doc: &Document,
    p: &Paragraph,
    range: Range<usize>,
    rule: &'static str,
    confidence: Confidence,
) -> Finding {
    let (line, column, start_byte, end_byte) = p.location(doc, range.clone());
    Finding {
        rule,
        confidence,
        line,
        column,
        start_byte,
        end_byte,
        quote: p.text[range].to_owned(),
    }
}

fn apostrophe(c: char) -> bool {
    matches!(c, '\'' | '’')
}

// Include internal apostrophes and hyphens in words, but leave terminal
// apostrophes for the possessive and quotation checks.
pub(super) fn words(s: &str) -> impl Iterator<Item = Range<usize>> + '_ {
    let mut chars = s.char_indices().peekable();
    std::iter::from_fn(move || {
        let (start, _) = chars.find(|(_, c)| c.is_alphabetic())?;
        while let Some(&(i, c)) = chars.peek() {
            if !c.is_alphanumeric()
                && !((apostrophe(c) || c == '-')
                    && s[i + c.len_utf8()..].starts_with(char::is_alphabetic))
            {
                break;
            }
            chars.next();
        }
        Some(start..chars.peek().map_or(s.len(), |&(i, _)| i))
    })
}

fn check_words(doc: &Document, p: &Paragraph, out: &mut Vec<Finding>) {
    let s = &p.text;
    let mut previous: Option<(Range<usize>, String)> = None;
    for range in words(s) {
        let word = &s[range.clone()];
        let lower = word.to_lowercase().replace('’', "'");
        if let Some((prev, last)) = &previous {
            if *last == lower && s[prev.end..range.start].chars().all(char::is_whitespace) {
                let article = matches!(lower.as_str(), "the" | "an" | "a");
                let confidence = if article
                    || matches!(
                        lower.as_str(),
                        "of" | "to" | "in" | "on" | "and" | "for" | "with"
                    ) {
                    Likely
                } else {
                    Review
                };
                out.push(finding(
                    doc,
                    p,
                    prev.start..range.end,
                    if article {
                        "repeated-article"
                    } else {
                        "repeated-word"
                    },
                    confidence,
                ));
            }
        }
        // A capitalized word may be a name or a contraction. Leave it for review.
        if word.starts_with(char::is_uppercase)
            && lower
                .strip_suffix("'s")
                .is_some_and(|base| base.ends_with('s') && base.chars().count() > 1)
        {
            out.push(finding(doc, p, range.clone(), "possessive-style", Review));
        }
        previous = Some((range, lower));
    }
}

fn punctuation(doc: &Document, p: &Paragraph, out: &mut Vec<Finding>) {
    let mut chars = p.text.char_indices().peekable();
    while let Some((start, c)) = chars.next() {
        if !matches!(c, ',' | ';' | ':' | '.') {
            continue;
        }
        while chars.peek().is_some_and(|(_, next)| *next == c) {
            chars.next();
        }
        let end = chars.peek().map_or(p.text.len(), |(i, _)| *i);
        if end - start >= 2 && !(c == '.' && end - start >= 3) {
            out.push(finding(doc, p, start..end, "repeated-punctuation", Likely));
        }
    }
}

fn quotes(doc: &Document, p: &Paragraph, stack: &mut Vec<(char, Finding)>, out: &mut Vec<Finding>) {
    let s = &p.text;
    // Continued speech repeats its opener at the start of the next paragraph.
    // Avoid pairing an unclosed quote with unrelated dialogue much later.
    if !s.trim_start().starts_with(['“', '‘', '"', '\'', '”', '’']) {
        out.extend(stack.drain(..).map(|(_, mark)| mark));
    }
    for (i, c) in s
        .char_indices()
        .filter(|(_, c)| matches!(c, '"' | '“' | '”' | '‘' | '’' | '\''))
    {
        let before = &s[..i];
        let after = &s[i + c.len_utf8()..];
        let prev = before.chars().next_back();
        let kind = if matches!(c, '"' | '“' | '”') {
            '"'
        } else {
            '\''
        };
        let same = stack.last().is_some_and(|(k, _)| *k == kind);
        if apostrophe(c) {
            if prev.is_some_and(char::is_alphanumeric)
                && (after.starts_with(char::is_alphanumeric)
                    || (!same && before.ends_with(['s', 'S'])))
            {
                continue;
            }
            // Common initial elisions and abbreviated years.
            if !prev.is_some_and(char::is_alphanumeric)
                && (after.starts_with(|v: char| v.is_ascii_digit())
                    || matches!(
                        after
                            .split(|v: char| !v.is_alphabetic())
                            .next()
                            .map(str::to_ascii_lowercase)
                            .as_deref(),
                        Some("tis" | "twas" | "em" | "cause" | "til" | "round" | "bout")
                    ))
            {
                continue;
            }
        }
        let first = before.trim().is_empty();
        let opens = match c {
            '“' | '‘' => true,
            '”' | '’' => false,
            _ => {
                first
                    || (!same
                        && !prev.is_some_and(char::is_alphanumeric)
                        && !after.starts_with(char::is_whitespace)
                        && !after.is_empty())
            }
        };
        // A speaker may repeat the opening quote at a paragraph boundary.
        if first && opens && same {
            continue;
        }
        let mark = || finding(doc, p, i..i + c.len_utf8(), "quotation-balance", Review);
        if opens {
            if same {
                out.push(stack.pop().unwrap().1);
            }
            stack.push((kind, mark()));
        } else if same {
            stack.pop();
        } else {
            out.push(mark());
        }
    }
}

fn scan(doc: &Document) -> Vec<Finding> {
    let mut out = vec![];
    let mut stack = vec![];
    for p in &doc.paragraphs {
        check_words(doc, p, &mut out);
        punctuation(doc, p, &mut out);
        quotes(doc, p, &mut stack, &mut out);
    }
    out.extend(stack.into_iter().map(|(_, f)| f));
    out.sort_by_key(|f| (f.start_byte, f.end_byte, f.rule));
    out.dedup_by_key(|f| (f.start_byte, f.end_byte, f.rule));
    out
}

pub(super) fn run(path: &Path, opts: &Options) -> Result<Status> {
    let project = Project::load(path).map_err(|e| e.message)?;
    let mut scenes = vec![];
    for file in source::select(&project, opts)? {
        let mut scene = Scene {
            path: file.path,
            registered: file.registered,
            revision: None,
            findings: vec![],
            error: None,
        };
        match Document::read(&project, &scene.path) {
            Ok(doc) => {
                scene.findings = scan(&doc);
                scene.revision = Some(doc.revision);
            }
            Err(error) => scene.error = Some(error),
        }
        scenes.push(scene);
    }
    for scene in &mut scenes {
        if let Some(rev) = &scene.revision {
            let current = project
                .root
                .text(&scene.path)
                .and_then(|raw| crate::stage::digest(&raw));
            if current.as_ref().ok() != Some(rev) {
                scene.error = Some("Source changed or became unreadable during scan".into());
                scene.findings.clear();
            }
        }
    }
    let checked = scenes.iter().filter(|s| s.error.is_none()).count();
    let count = scenes.iter().map(|s| s.findings.len()).sum::<usize>();
    let complete = checked == scenes.len();
    let status = if complete { "complete" } else { "partial" };
    if opts.json {
        println!(
            "{}",
            serde_json::json!({"version":1,"mode":"deterministic","status":status,
            "possessive_style":"apostrophe-only","checked":checked,"total":scenes.len(),"findings":count,"scenes":scenes})
        );
    } else {
        for scene in &scenes {
            if let Some(error) = &scene.error {
                eprintln!("{}: {error}", scene.path);
            }
            for f in &scene.findings {
                println!(
                    "{}:{}:{}: {} ({}) {:?}",
                    scene.path,
                    f.line,
                    f.column,
                    f.rule,
                    if f.confidence == Likely {
                        "likely"
                    } else {
                        "review"
                    },
                    f.quote
                );
            }
        }
        println!(
            "{status}  {checked}/{} scenes checked, {count} findings",
            scenes.len()
        );
    }
    Ok(if complete {
        Status::Success
    } else {
        Status::Export
    })
}
