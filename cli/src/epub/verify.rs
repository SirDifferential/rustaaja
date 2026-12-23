use crate::{
    Diagnostic, Severity,
    project::{Result, issue},
    stage::{invalid, run},
    versions::{EPUBCHECK, meets_minimum},
};
use std::{collections::BTreeSet, fs, path::Path};
pub(crate) fn verify(dir: &Path, members: &[String], warnings: &mut Vec<Diagnostic>) -> Result<()> {
    let output = run(
        dir,
        "epubcheck",
        &[
            "book.epub",
            "--quiet",
            "--locale",
            "en",
            "--json",
            "report.json",
        ],
    )?;
    let report: serde_json::Value = fs::read(dir.join("report.json"))
        .ok()
        .and_then(|data| serde_json::from_slice(&data).ok())
        .ok_or_else(|| invalid("EPUBCheck failed without a valid JSON report"))?;
    let messages = report["messages"]
        .as_array()
        .ok_or_else(|| invalid("invalid EPUBCheck messages"))?;
    for msg in messages {
        let severity = msg["severity"].as_str().unwrap_or("");
        let text = format!(
            "EPUBCheck {}: {}",
            msg["ID"].as_str().unwrap_or("?"),
            msg["message"]
                .as_str()
                .unwrap_or("unknown validation problem")
        );
        match severity {
            "WARNING" | "WARN" => {
                let mut d = issue("W0502", "", text);
                d.severity = Severity::Warning;
                warnings.push(*d)
            }
            "INFO" | "USAGE" => {}
            _ => return Err(invalid(text)),
        }
    }
    if !output.status.success() {
        return Err(invalid("EPUBCheck returned failure"));
    }
    let checker = &report["checker"];
    if !checker["checkerVersion"]
        .as_str()
        .is_some_and(|v| meets_minimum(v, EPUBCHECK))
    {
        return Err(invalid(format!(
            "EPUBCheck report requires checkerVersion {EPUBCHECK} or newer"
        )));
    }
    if checker["nFatal"] != 0
        || checker["nError"] != 0
        || report["publication"]["ePubVersion"] != "3.3"
    {
        return Err(invalid("unexpected EPUBCheck validation summary"));
    }
    let items = report["items"]
        .as_array()
        .ok_or_else(|| invalid("missing EPUBCheck item list"))?;
    let expected: BTreeSet<_> = members.iter().map(String::as_str).collect();
    let mut found = BTreeSet::new();
    let mut referenced = BTreeSet::new();
    for item in items {
        let path = item["fileName"]
            .as_str()
            .ok_or_else(|| invalid("missing EPUB item path"))?;
        if !found.insert(path) || item["isScripted"] != false {
            return Err(invalid("duplicate or scripted EPUB item"));
        }
        if path.starts_with("EPUB/")
            && path != "EPUB/package.opf"
            && !item["id"].as_str().is_some_and(|s| s.starts_with('r'))
        {
            return Err(invalid(format!("unmanifested item {path}")));
        }
        for link in item["referencedItems"].as_array().into_iter().flatten() {
            let href = link.as_str().ok_or_else(|| invalid("invalid reference"))?;
            let resource = href.split('#').next().unwrap();
            if !expected.contains(resource) {
                return Err(invalid("external or missing EPUB resource"));
            }
            referenced.insert(resource);
        }
    }
    if found != expected
        || expected
            .iter()
            .any(|p| p.starts_with("EPUB/asset-") && !referenced.contains(p))
    {
        return Err(invalid("EPUB resource list mismatch or unused asset"));
    }

    Ok(())
}
