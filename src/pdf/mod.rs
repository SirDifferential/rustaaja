//! Typst 0.15.1 paperback adapter. The engine executes a fixed program only.
mod plan;
mod verify;
use crate::{
    Diagnostic, Severity,
    compiler::ResolvedDocument,
    project::{
        Project, Result, issue,
        profile::{Profile, points},
    },
    stage::{invalid, run, write},
};
use serde::{Deserialize, Serialize};
use serde_json::{Value, json};
use std::{collections::BTreeSet, fs, path::Path};

#[derive(Serialize, Clone, Copy)]
struct Geometry {
    width: f64,
    height: f64,
    facing: bool,
    // inner, outer, top, bottom in points
    margin: [f64; 4],
    bleed: [f64; 4],
}
impl Geometry {
    fn new(p: &Profile) -> Self {
        let page = p.page.as_ref().unwrap();
        let m = p.margins.as_ref().unwrap();
        let b = p.bleed.as_ref().unwrap();
        let pt = |v: &Option<String>| points(v.as_ref().unwrap(), 0.);
        Self {
            width: pt(&page.trim_width),
            height: pt(&page.trim_height),
            facing: page.facing_pages.unwrap(),
            margin: [pt(&m.inner), pt(&m.outer), pt(&m.top), pt(&m.bottom)],
            bleed: [pt(&b.inner), pt(&b.outer), pt(&b.top), pt(&b.bottom)],
        }
    }
    fn sheet(self) -> (f64, f64) {
        (
            self.width + self.bleed[0] + self.bleed[1],
            self.height + self.bleed[2] + self.bleed[3],
        )
    }
    fn area(self) -> (f64, f64) {
        (
            self.width - self.margin[0] - self.margin[1],
            self.height - self.margin[2] - self.margin[3],
        )
    }
}

#[derive(Deserialize)]
struct Marker {
    id: String,
    page: usize,
    n: usize,
}

pub(crate) struct Proof {
    g: Geometry,
    chunks: Vec<Value>,
    markers: Vec<Marker>,
    fonts: BTreeSet<String>,
    roman: bool,
    toc: bool,
    partial: bool,
}

fn warning(warnings: &mut Vec<Diagnostic>, msg: impl Into<String>) {
    let mut d = issue("W0504", "", msg);
    d.severity = Severity::Warning;
    warnings.push(*d);
}

fn check_tools(dir: &Path) -> Result<()> {
    for (tool, version) in [
        ("typst", "0.15.1"),
        ("qpdf", "11.9.0"),
        ("pdfinfo", "24.02.0"),
        ("pdffonts", "24.02.0"),
        ("pdfimages", "24.02.0"),
        ("pdftotext", "24.02.0"),
    ] {
        let r = run(
            dir,
            tool,
            &[if tool.starts_with("pdf") {
                "-v"
            } else {
                "--version"
            }],
        )?;
        if !r.status.success()
            || !String::from_utf8_lossy(&[r.stdout, r.stderr].concat())
                .split_whitespace()
                .any(|v| v == version)
        {
            return Err(issue("E0602", "", format!("expected {tool} {version}")));
        }
    }
    Ok(())
}

pub(super) fn output(dir: &Path, tool: &str, args: &[&str]) -> Result<Vec<u8>> {
    let result = run(dir, tool, args)?;
    if !result.status.success() || tool == "typst" && !result.stderr.is_empty() {
        let log = String::from_utf8_lossy(&result.stderr);
        let reason = log
            .lines()
            .next()
            .unwrap_or("command exited unsuccessfully");
        return Err(issue("E0501", "", format!("{tool} {}: {reason}", args[0])));
    }
    Ok(result.stdout)
}

fn objects(dir: &Path, file: &str) -> Result<Value> {
    serde_json::from_slice(&output(dir, "qpdf", &["--json", file])?)
        .map_err(|_| invalid("invalid qpdf JSON"))
}

// Edit only the trailer and catalog. qpdf discards the unreachable Info
// and XMP objects when serializing, then we re-open the rewritten PDF.
fn strip(dir: &Path) -> Result<()> {
    let mut pdf = objects(dir, "raw.pdf")?;
    let objects = &mut pdf["qpdf"][1];
    let mut trailer = objects["trailer"].take();
    let root = format!(
        "obj:{}",
        trailer["value"]["/Root"]
            .as_str()
            .ok_or_else(|| invalid("missing PDF root"))?
    );
    let mut catalog = objects[&root].take();
    for (obj, key) in [(&mut trailer, "/Info"), (&mut catalog, "/Metadata")] {
        obj["value"]
            .as_object_mut()
            .ok_or_else(|| invalid("invalid PDF dictionary"))?
            .remove(key);
    }
    let patch = json!({"qpdf":[pdf["qpdf"][0],{"trailer":trailer,(root):catalog}]});
    write(
        &dir.join("patch.json"),
        &serde_json::to_vec(&patch).unwrap(),
    )?;
    output(
        dir,
        "qpdf",
        &[
            "raw.pdf",
            "--update-from-json=patch.json",
            "--deterministic-id",
            "book.pdf",
        ],
    )?;
    Ok(())
}

pub(crate) fn compile(
    project: &Project,
    doc: &ResolvedDocument,
    dir: &Path,
    members: &mut Vec<String>,
    warnings: &mut Vec<Diagnostic>,
) -> Result<Proof> {
    check_tools(dir)?;
    fs::create_dir(dir.join("fonts")).map_err(|e| issue("E0601", "build", e.to_string()))?;
    members.extend(["interior.typ", "plan.json", "raw.pdf", "patch.json"].map(String::from));
    let g = Geometry::new(&doc.profile);
    let (plan, fonts) = plan::build(project, doc, g, dir, members, warnings)?;
    write(&dir.join("interior.typ"), include_bytes!("interior.typ"))?;
    write(&dir.join("plan.json"), &serde_json::to_vec(&plan).unwrap())?;
    let common = [
        "--ignore-system-fonts",
        "--ignore-embedded-fonts",
        "--font-path",
        "fonts",
        "--root",
        ".",
        "--creation-timestamp",
        "1704067200",
        "-j",
        "2",
    ];
    let mut args = vec![
        "compile",
        "--no-pdf-tags",
        "--pdf-standard",
        "1.7",
        "--diagnostic-format",
        "short",
    ];
    args.extend(common);
    args.extend(["interior.typ", "raw.pdf"]);
    output(dir, "typst", &args)?;
    let mut args = vec!["eval", "--in", "interior.typ"];
    args.extend(common);
    args.push("query(metadata).map(m => (id:m.value,page:m.location().page(),n:counter(page).at(m.location()).first()))");
    let markers = serde_json::from_slice(&output(dir, "typst", &args)?)
        .map_err(|_| invalid("cannot read Typst page anchors"))?;
    strip(dir)?;
    Ok(Proof {
        g,
        chunks: plan.chunks,
        markers,
        fonts,
        roman: plan.roman,
        toc: !plan.toc.is_empty(),
        partial: doc.partial,
    })
}
