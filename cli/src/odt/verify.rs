use crate::{
    project::{Result, issue},
    stage::{invalid, run},
};
use std::{
    collections::BTreeSet,
    fs,
    path::{Path, PathBuf},
};

// All queried attributes are generated names, never user text. xmllint
// returns a nonzero exit code for an empty node set. Include the required
// root version attribute as a sentinel and filter it from the results.
fn attrs(dir: &Path, file: &str, expr: &str) -> Result<BTreeSet<String>> {
    let query = format!("/*/@*[local-name()='version'] | {expr}");
    let output = run(dir, "xmllint", &["--nonet", "--xpath", &query, file])?;
    if !output.status.success() {
        return Err(invalid(format!("ODF XPath check failed for {file}")));
    }
    Ok(String::from_utf8_lossy(&output.stdout)
        .split('"')
        .skip(1)
        .step_by(2)
        .skip(1)
        .map(str::to_owned)
        .collect())
}

fn check_links(dir: &Path, members: &[String]) -> Result<()> {
    let declared = attrs(
        dir,
        "META-INF/manifest.xml",
        "//@*[local-name()='full-path']",
    )?;
    let mut expected: BTreeSet<_> = members
        .iter()
        .filter(|s| !matches!(s.as_str(), "mimetype" | "META-INF/manifest.xml"))
        .cloned()
        .collect();
    expected.insert("/".to_string());
    if declared != expected {
        return Err(invalid("ODT resource manifest mismatch"));
    }
    for (suffix, media) in [
        ("/", super::MIME),
        (".xml", "text/xml"),
        (".png", "image/png"),
        (".jpg", "image/jpeg"),
    ] {
        let matching = attrs(
            dir,
            "META-INF/manifest.xml",
            &format!("//*[@*[local-name()='media-type']='{media}']/@*[local-name()='full-path']"),
        )?;
        if matching
            != expected
                .iter()
                .filter(|s| s.ends_with(suffix))
                .cloned()
                .collect()
        {
            return Err(invalid(format!(
                "ODT manifest media type mismatch for {media}"
            )));
        }
    }
    let images = attrs(dir, "content.xml", "//@*[local-name()='href']")?;
    if images
        != expected
            .into_iter()
            .filter(|p| p.starts_with("Pictures/"))
            .collect()
    {
        return Err(invalid("ODT picture reference mismatch"));
    }
    for (family, nodes) in [
        (
            "paragraph",
            "local-name()='p' or local-name()='h' or local-name()='index-title-template' or local-name()='table-of-content-entry-template'",
        ),
        ("text", "local-name()='span'"),
    ] {
        let names = attrs(
            dir,
            "styles.xml",
            &format!(
                "//*[local-name()='style' and @*[local-name()='family']='{family}']/@*[local-name()='name']"
            ),
        )?;
        let used = attrs(
            dir,
            "content.xml",
            &format!("//*[{nodes}]/@*[local-name()='style-name']"),
        )?;
        if !used.is_subset(&names) {
            return Err(invalid(format!("undefined ODT {family} style")));
        }
    }
    for (element, attr) in [
        ("page-layout", "page-layout-name"),
        ("font-face", "font-name"),
    ] {
        let names = attrs(
            dir,
            "styles.xml",
            &format!("//*[local-name()='{element}']/@*[local-name()='name']"),
        )?;
        let used = attrs(dir, "styles.xml", &format!("//@*[local-name()='{attr}']"))?;
        if !used.is_subset(&names) {
            return Err(invalid(format!("undefined ODT {element}")));
        }
    }
    Ok(())
}

pub(crate) fn verify(dir: &Path, members: &[String]) -> Result<()> {
    let root = std::env::var_os("ODF_SCHEMA_DIR")
        .map(PathBuf::from)
        .unwrap_or_else(|| PathBuf::from("/opt/odf-1.3"));
    for file in members {
        // Validate the exact bytes that were packed, including picture files.
        let packed = run(dir, "unzip", &["-p", "book.odt", file])?;
        if !packed.status.success()
            || fs::read(dir.join(file)).ok().as_ref() != Some(&packed.stdout)
        {
            return Err(invalid(format!("ODT member differs from staged {file}")));
        }
        if !file.ends_with(".xml") {
            continue;
        }
        let schema = root.join(if file.starts_with("META-INF/") {
            "manifest.rng"
        } else {
            "document.rng"
        });
        if !schema.is_absolute() || !schema.is_file() {
            return Err(issue(
                "E0602",
                "",
                "ODF_SCHEMA_DIR must point to local ODF 1.3 document.rng and manifest.rng",
            ));
        }
        let output = run(
            dir,
            "xmllint",
            &[
                "--nonet",
                "--noout",
                "--relaxng",
                schema
                    .to_str()
                    .ok_or_else(|| issue("E0602", "", "invalid schema path"))?,
                file,
            ],
        )?;
        if !output.status.success() {
            return Err(invalid(format!(
                "ODF 1.3 schema validation failed for {file}: {}",
                String::from_utf8_lossy(&output.stderr)
                    .lines()
                    .next()
                    .unwrap_or_default()
            )));
        }
    }
    check_links(dir, members)
}
