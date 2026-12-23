//! Runtime minimums for the publishing tools. Compare numeric components so
//! Poppler's zero-padded months and multi-digit minor versions sort correctly.
use crate::{
    project::{Result, issue},
    stage::run,
};
use std::path::Path;

pub(crate) const EPUBCHECK: &str = "5.2.1";
const POPPLER: &str = "24.02.0";

fn release(raw: &str) -> Option<[u32; 3]> {
    let mut parts = raw.split('.');
    let mut numbers = [0; 3];
    for n in &mut numbers {
        let part = parts.next()?;
        if !part.bytes().all(|b| b.is_ascii_digit()) {
            return None;
        }
        *n = part.parse().ok()?;
    }
    parts.next().is_none().then_some(numbers)
}

pub(crate) fn meets_minimum(found: &str, minimum: &str) -> bool {
    matches!((release(found),release(minimum)), (Some(actual),Some(required)) if actual >= required)
}

fn banner_version<'a>(tool: &str, line: &'a str) -> Option<&'a str> {
    let mut words = line.split_whitespace();
    if !words.next()?.eq_ignore_ascii_case(tool) {
        return None;
    }
    let token = words.next()?;
    let token = if token == "version" {
        words.next()?
    } else {
        token
    };
    Some(token.strip_prefix('v').unwrap_or(token))
}

fn check(dir: &Path, tool: &str, flag: &str, minimum: &str) -> Result<()> {
    let output = run(dir, tool, &[flag])?;
    let stdout = String::from_utf8_lossy(&output.stdout);
    let stderr = String::from_utf8_lossy(&output.stderr);
    let found = stdout
        .lines()
        .chain(stderr.lines())
        .find_map(|line| banner_version(tool, line));
    if output.status.success() && found.is_some_and(|v| meets_minimum(v, minimum)) {
        return Ok(());
    }
    let reason = match found {
        _ if !output.status.success() => format!("{tool} {flag} failed"),
        Some(v) if release(v).is_some() => format!("found {v}"),
        _ => "could not read a release version".into(),
    };
    Err(issue(
        "E0602",
        "",
        format!("{tool} {minimum} or newer required, {reason}"),
    ))
}

pub(crate) fn epub() -> Result<()> {
    check(Path::new("."), "epubcheck", "--version", EPUBCHECK)
}

pub(crate) fn pdf(dir: &Path) -> Result<()> {
    check(dir, "typst", "--version", "0.15.1")?;
    check(dir, "qpdf", "--version", "11.9.0")?;
    for tool in ["pdfinfo", "pdffonts", "pdfimages", "pdftotext"] {
        check(dir, tool, "-v", POPPLER)?;
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn release_banners_and_numeric_order() {
        for (tool, line, minimum, accepted) in [
            ("qpdf", "qpdf version 12.2.0", "11.9.0", true),
            ("qpdf", "qpdf version 11.10.0", "11.9.0", true),
            ("qpdf", "qpdf version 11.8.99", "11.9.0", false),
            ("typst", "typst 0.15.1 (9dfd3a08)", "0.15.1", true),
            ("typst", "typst 0.16.0", "0.15.1", true),
            ("typst", "typst 0.15.0", "0.15.1", false),
            ("pdfinfo", "pdfinfo version 24.2.0", POPPLER, true),
            ("pdfimages", "pdfimages version 25.03.0", POPPLER, true),
            ("pdffonts", "pdffonts version 23.12.0", POPPLER, false),
            ("epubcheck", "EPUBCheck v5.3.0", EPUBCHECK, true),
            ("epubcheck", "EPUBCheck v5.2.0", EPUBCHECK, false),
        ] {
            let v = banner_version(tool, line).unwrap();
            assert_eq!(meets_minimum(v, minimum), accepted, "{line}");
        }
    }

    #[test]
    fn unrelated_or_malformed_versions_do_not_pass() {
        assert_eq!(banner_version("qpdf", "unrelated version 12.2.0"), None);
        for v in [
            "",
            "12",
            "12.2",
            "12.2.0.1",
            "12.2.x",
            "11.9.0-rc1",
            "4294967296.0.0",
        ] {
            assert!(!meets_minimum(v, "11.9.0"));
        }
    }
}
