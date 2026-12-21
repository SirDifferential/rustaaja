//! Exercise the real ZIP tools and pinned EPUBCheck against disposable projects.
use novel::project::init;
use serde_json::Value;
use std::{
    fs,
    io::Write,
    os::unix::fs::PermissionsExt,
    path::{Path, PathBuf},
    process::{Command, Stdio},
    sync::atomic::{AtomicUsize, Ordering},
};

struct Temp(PathBuf);
impl Temp {
    fn new() -> Self {
        static NEXT: AtomicUsize = AtomicUsize::new(0);
        let path = Path::new(env!("CARGO_MANIFEST_DIR"))
            .join("target")
            .join(format!(
                "epub-case-{}-{}",
                std::process::id(),
                NEXT.fetch_add(1, Ordering::Relaxed)
            ));
        fs::create_dir(&path).unwrap();
        Self(path)
    }
    fn starter(text: &str) -> Self {
        let t = Self::new();
        init(&t.0).unwrap();
        t.write("manuscript/part-one/chapter-one/scene-one.txt", text);
        t
    }
    fn write(&self, path: &str, data: &str) {
        fs::write(self.0.join(path), data).unwrap()
    }
    fn example() -> Self {
        fn copy(src: &Path, dst: &Path) {
            for e in fs::read_dir(src).unwrap() {
                let e = e.unwrap();
                if e.file_name() == "build" {
                    continue;
                }
                let dest = dst.join(e.file_name());
                if e.file_type().unwrap().is_dir() {
                    fs::create_dir(&dest).unwrap();
                    copy(&e.path(), &dest)
                } else {
                    assert!(e.file_type().unwrap().is_file());
                    fs::copy(e.path(), dest).unwrap();
                }
            }
        }
        let t = Self::new();
        copy(Path::new("examples/example-novel"), &t.0);
        t
    }
    fn run(&self, args: &[&str], status: i32) -> Vec<Value> {
        let out = Command::new(env!("CARGO_BIN_EXE_novel"))
            .current_dir(&self.0)
            .env(
                "PATH",
                format!("{}:{}", self.0.display(), std::env::var("PATH").unwrap()),
            )
            .args(["--format", "ndjson", "build", "epub"])
            .args(args)
            .output()
            .unwrap();
        assert_eq!(out.status.code(), Some(status), "{out:?}");
        assert!(out.stderr.is_empty());
        let events: Vec<Value> = std::str::from_utf8(&out.stdout)
            .unwrap()
            .lines()
            .map(|s| serde_json::from_str(s).unwrap())
            .collect();
        for (i, e) in events.iter().enumerate() {
            assert_eq!(e["seq"], i + 1);
        }
        assert_eq!(events.last().unwrap()["exit_code"], status);
        assert_eq!(
            events.iter().filter(|e| e["event"] == "artifact").count(),
            usize::from(status == 0)
        );
        events
    }
    fn build(&self, args: &[&str]) -> PathBuf {
        let events = self.run(args, 0);
        let artifact = &events[events.len() - 2];
        assert_eq!(artifact["event"], "artifact");
        assert_eq!(events[events.len() - 3]["phase"], "publish");
        self.0.join(artifact["path"].as_str().unwrap())
    }
}
impl Drop for Temp {
    fn drop(&mut self) {
        fs::remove_dir_all(&self.0).unwrap()
    }
}

fn read(file: &Path, member: &str) -> String {
    let out = Command::new("unzip")
        .arg("-p")
        .arg(file)
        .arg(format!("EPUB/{member}"))
        .output()
        .unwrap();
    assert!(out.status.success());
    String::from_utf8(out.stdout).unwrap()
}
fn xpath(xml: &str, expr: &str) -> String {
    let mut cmd = Command::new("xmllint")
        .args(["--nonet", "--xpath", expr, "-"])
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .spawn()
        .unwrap();
    cmd.stdin.take().unwrap().write_all(xml.as_bytes()).unwrap();
    let out = cmd.wait_with_output().unwrap();
    assert!(out.status.success());
    String::from_utf8(out.stdout).unwrap().trim().into()
}
fn pages(file: &Path) -> Vec<String> {
    let opf = read(file, "package.opf");
    let ids = xpath(&opf, "//*[local-name()='itemref']/@idref");
    ids.split('"')
        .skip(1)
        .step_by(2)
        .map(|id| {
            let href = xpath(&opf, &format!("string(//*[@id='{id}']/@href)"));
            read(file, &href)
        })
        .collect()
}

#[test]
fn full_spine_nav_assets_and_deterministic_archive() {
    let t = Temp::example();
    let file = t.build(&["--strict"]);
    let bytes = fs::read(&file).unwrap();
    assert_eq!(&bytes[30..58], b"mimetypeapplication/epub+zip");
    assert_eq!(bytes[8..10], [0, 0]);
    assert_eq!(bytes[28..30], [0, 0]);
    assert_eq!(bytes, fs::read(t.build(&[])).unwrap());
    let opf = read(&file, "package.opf");
    assert!(opf.contains("urn:uuid:"));
    assert_eq!(xpath(&opf, "count(//*[@properties='cover-image'])"), "1");
    assert_eq!(xpath(&opf, "count(//*[@media-type='image/png'])"), "1");
    let spine = pages(&file);
    assert_eq!(spine.len(), 16);
    assert!(spine[0].contains("class=\"plate\""));
    assert_eq!(spine[4], read(&file, "nav.xhtml"));
    assert_eq!(xpath(&spine[4], "count(//*[local-name()='a'])"), "9");
    for link in xpath(&spine[4], "//*[local-name()='a']/@href")
        .split('"')
        .skip(1)
        .step_by(2)
    {
        let (page, id) = link.split_once('#').unwrap();
        assert_eq!(
            xpath(
                &read(&file, page),
                &format!("count(//*[local-name()='h1' and @id='{id}'])")
            ),
            "1"
        );
    }
    assert!(spine[8].contains("Chapter One</h1>") && !spine[8].contains("<img"));
    assert!(spine[9].contains("<img") && !spine[9].contains("<h1"));
    assert!(spine[10].contains("</div><p>Mara") && spine[10].contains("<figcaption>"));
    assert!(spine[10].contains("glass—and"));
    assert!(spine.last().unwrap().contains("The Lantern Song"));
    assert!(spine.iter().all(|s| !s.contains(" style=")));
    let css = read(&file, "style.css");
    for rule in css.split_terminator('}').filter(|s| !s.trim().is_empty()) {
        let (selector, declarations) = rule.split_once('{').unwrap();
        for declaration in declarations.split(';').filter(|s| !s.trim().is_empty()) {
            let (name, value) = declaration.split_once(':').unwrap();
            if name.trim() == "font-family" {
                assert!(matches!(selector.trim(), "@font-face" | ".t-epigraph"))
            }
            if name.trim() == "font-size" {
                assert!(selector.trim().starts_with(".t-") && value.trim().ends_with("em"))
            }
        }
    }
    assert!(css.contains("@font-face") && css.contains(".t-epigraph { font-family:"));
}

#[test]
fn partial_mandatory_navigation_and_art_only() {
    let t = Temp::example();
    let file = t.build(&["--chapters", "2"]);
    assert!(
        file.file_name()
            .unwrap()
            .to_str()
            .unwrap()
            .starts_with("epub-partial-")
    );
    let opf = read(&file, "package.opf");
    assert!(!opf.contains("cover-image") && !opf.contains("asset-"));
    let p = pages(&file);
    assert_eq!(p.len(), 1);
    assert!(p[0].contains("Chapter Two — The Crossing"));
    let nav = read(&file, "nav.xhtml");
    assert_eq!(xpath(&nav, "count(//*[local-name()='a'])"), "1");
    assert!(!nav.contains("Part One") && !nav.contains("Lantern Song"));
    assert!(!read(&file, "style.css").contains("font-family"));
    let art = t.build(&["--scene", "manuscript/part-one/arrival/illustration.txt"]);
    assert_ne!(file, art);
    let p = pages(&art);
    assert_eq!(p.len(), 2);
    assert!(p[0].contains("Chapter One</h1>") && p[1].contains("<img"));
    assert!(!read(&art, "package.opf").contains("cover-image"));
    assert!(!t.0.join("build/epub.epub").exists());
}

#[test]
fn split_nested_scopes_plain_text_and_escaping() {
    let t = Temp::starter(
        "[quotation]\n[epigraph]\nFirst & <one> [emphasis]inside[/emphasis].\n\nSecond paragraph with distinct content.\n\nThird paragraph with distinct content.\n[/epigraph]\n[/quotation]\n\nPlain https://example.org/?a&b",
    );
    let font = "assets/fonts/DejaVuSansMono.ttf";
    fs::copy(format!("examples/example-novel/{font}"), t.0.join(font)).unwrap();
    t.write(
        "book.toml",
        "schema_version=1\n[book]\ntitle='A & <B>'\nauthor='Writer'\nlanguage='en'",
    );
    t.write(
        "export-profiles/test.toml",
        r#"target="epub"
[epub]
max_content_bytes=355
[publication]
isbn="9780000000002"
[frontmatter]
title_page=false
table_of_contents=false
[fonts.note]
file="assets/fonts/DejaVuSansMono.ttf"
[styles.epigraph]
font="note"
[styles.quotation]
italic=true
[styles.emphasis]
italic=false"#,
    );
    let file = t.build(&["--export-profile", "test"]);
    let opf = read(&file, "package.opf");
    assert!(opf.contains("urn:isbn:9780000000002") && opf.contains("A &amp; &lt;B&gt;"));
    let p = pages(&file);
    assert!(p.len() >= 4);
    let all = p.join("");
    assert_eq!(all.matches("<h1 id=").count(), 1);
    assert_eq!(all.matches("class=\"t-epigraph\"").count(), 3);
    assert!(all.contains("<span class=\"t-emphasis\">inside</span>"));
    let text = p
        .iter()
        .map(|x| xpath(x, "string(//*[local-name()='body'])"))
        .collect::<String>();
    assert_eq!(
        text,
        "ISBN 9780000000002Chapter 1First & <one> inside.Second paragraph with distinct content.Third paragraph with distinct content.Plain https://example.org/?a&b"
    );
    assert!(!p.last().unwrap().contains("t-epigraph"));
    assert!(read(&file, "style.css").contains(".t-emphasis { font-style: normal;"));
    assert_eq!(read(&file, "nav.xhtml").matches("<a href=").count(), 1);
}

#[test]
fn failures_preserve_published_bytes_and_isolate_validator_output() {
    let t = Temp::starter("Initial words.");
    let file = t.build(&[]);
    let before = fs::read(&file).unwrap();
    t.write(
        "manuscript/part-one/chapter-one/scene-one.txt",
        "Replacement.",
    );
    t.write(
        "epubcheck",
        r#"#!/bin/sh
if [ "$1" = "--version" ]; then echo "EPUBCheck v5.2.1"; exit 0; fi
echo noisy
echo noisy >&2
exit 1
"#,
    );
    fs::set_permissions(t.0.join("epubcheck"), fs::Permissions::from_mode(0o700)).unwrap();
    assert!(t.run(&[], 3).iter().any(|e| e["code"] == "E0502"));
    assert_eq!(fs::read(&file).unwrap(), before);
    fs::remove_file(t.0.join("epubcheck")).unwrap();
    t.write(
        "export-profiles/epub.toml",
        "target='epub'\n[epub]\nmax_content_bytes=100",
    );
    assert!(
        t.run(&["--strict"], 1)
            .iter()
            .any(|e| e["code"] == "W0501" && e["severity"] == "warning")
    );
    assert_eq!(fs::read(&file).unwrap(), before);
    assert_eq!(fs::read_dir(t.0.join("build")).unwrap().count(), 2);
}

#[test]
fn edits_and_overlapping_publications_are_rejected() {
    use novel::{
        compiler::{Selection, Source},
        epub::Stage,
        project::Project,
    };
    let t = Temp::starter("This chapter is being edited.");
    let project = Project::load(&t.0).unwrap();
    let doc = Source::read(&project)
        .unwrap()
        .compile("epub", &Selection::Full)
        .unwrap();
    let mut stage = Stage::create(&project, "epub", &doc).unwrap();
    let other = Stage::create(&project, "epub", &doc);
    assert_eq!(other.err().unwrap().code, "E0603");
    t.write("manuscript/part-one/chapter-one/scene-one.txt", "New text.");
    stage.verify().unwrap();
    assert_eq!(stage.publish().unwrap_err().code, "E0603");
    assert!(!t.0.join("build/epub.epub").exists());
    t.write("build/epub.epub", "unrelated");
    assert!(t.run(&[], 4).iter().any(|e| e["code"] == "E0603"));
    assert_eq!(fs::read(t.0.join("build/epub.epub")).unwrap(), b"unrelated");
}

#[test]
fn chapter_twenty_one_opens_with_multiple_plates() {
    let t = Temp::starter("Opening.");
    let mut structure = fs::read_to_string(t.0.join("structure.toml")).unwrap();
    for n in 2..=21 {
        let dir = t.0.join(format!("manuscript/part-one/c-{n}"));
        fs::create_dir(&dir).unwrap();
        structure.push_str(&format!(
            "\n[[parts.chapters]]\ndirectory='c-{n}'\nscenes=['text.txt']\n"
        ));
        fs::write(dir.join("text.txt"), "Text.").unwrap();
    }
    t.write("structure.toml", &structure);
    t.write(
        "export-profiles/epub.toml",
        "target='epub'\n[headings]\nchapter_number_format='english-words'",
    );
    let image = "assets/images/lantern.png";
    fs::copy(format!("examples/example-novel/{image}"), t.0.join(image)).unwrap();
    t.write(
        "manuscript/part-one/c-21/text.txt",
        r#"[image src="assets/images/lantern.png" layout="fullpage" alt="First & last" /]
[pagebreak /]
[image src="assets/images/lantern.png" layout="fullpage" alt="Second" /]

Final words."#,
    );
    let file = t.build(&["--chapters", "21"]);
    let p = pages(&file);
    assert_eq!(p.len(), 4);
    assert!(p[0].contains("Chapter Twenty-One</h1>"));
    assert!(p[1].contains("First &amp; last") && p[2].contains("Second"));
    assert!(p[3].contains("<p>Final words.</p>"));
    assert_eq!(p.join("").matches("<h1").count(), 1);
    assert_eq!(read(&file, "nav.xhtml").matches("<a href=").count(), 1);
    assert_eq!(read(&file, "package.opf").matches("image/png").count(), 1);
}
