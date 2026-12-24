use novel::project::{Structure, init};
use serde_json::{Value, json};
use std::{
    fs,
    os::unix::fs::symlink,
    path::{Path, PathBuf},
    process::Command,
    sync::atomic::{AtomicUsize, Ordering},
};

struct Temp(PathBuf);
impl Temp {
    fn new() -> Self {
        static NEXT: AtomicUsize = AtomicUsize::new(0);
        let dir = PathBuf::from(env!("CARGO_MANIFEST_DIR"))
            .join("../target")
            .join(format!(
                "case-{}-{}",
                std::process::id(),
                NEXT.fetch_add(1, Ordering::Relaxed)
            ));
        fs::create_dir_all(dir.parent().unwrap()).unwrap();
        fs::create_dir(&dir).unwrap();
        Self(dir)
    }
}
impl Drop for Temp {
    fn drop(&mut self) {
        fs::remove_dir_all(&self.0).unwrap();
    }
}
fn fixture() -> (Temp, Structure) {
    let t = Temp::new();
    init(&t.0).unwrap();
    let p = t.0.join("manuscript/part-one");
    for name in ["z", "a", "b"] {
        fs::create_dir(p.join(name)).unwrap();
        fs::write(p.join(name).join("body.txt"), "Scene").unwrap();
    }
    fs::create_dir(t.0.join("backmatter/end")).unwrap();
    fs::write(t.0.join("backmatter/end/body.txt"), "End").unwrap();
    let s = serde_json::from_value(
        json!({"parts":[{"directory":"part-one","title":"One","chapters":[
    {"directory":"z","scenes":["body.txt"]},
    {"directory":"a","title":"Pause","scenes":[{"file":"body.txt","separator_after":"image"}]},
    {"directory":"b","title":"After","numbered":true,"scenes":["body.txt"]}
 ]}],"backmatter":[{"directory":"end","title":"Notes","scenes":["body.txt"]}]}),
    )
    .unwrap();
    (t, s)
}

#[test]
fn init_refuses_overwrite_and_links() {
    let t = Temp::new();
    let dest = t.0.join("fresh");
    let run = || {
        Command::new(env!("CARGO_BIN_EXE_rustaaja-cli"))
            .args(["--format", "ndjson", "init"])
            .arg(&dest)
            .output()
            .unwrap()
    };
    let result = run();
    assert!(result.status.success());
    let events: Vec<Value> = String::from_utf8(result.stdout)
        .unwrap()
        .lines()
        .map(|l| serde_json::from_str(l).unwrap())
        .collect();
    assert_eq!(events[1]["event"], "initialized");
    assert_eq!(events[2]["code"], "W0101");
    assert_eq!(events[3]["warnings"], 1);
    assert_eq!(
        fs::read_to_string(dest.join(".gitignore")).unwrap(),
        "/build/\n/.rustaaja-gui/stats.toml\n"
    );
    assert!(!dest.join(".git").exists());
    fs::write(dest.join("book.toml"), "preserve").unwrap();
    assert_eq!(run().status.code(), Some(4));
    assert_eq!(
        fs::read_to_string(dest.join("book.toml")).unwrap(),
        "preserve"
    );
    symlink(&dest, t.0.join("alias")).unwrap();
    assert_eq!(init(&t.0.join("alias/nested")).unwrap_err().code, "E0106");
    assert!(!dest.join("nested").exists());
}

#[test]
fn ordered_tree_and_unparsed_exclusions() {
    let (t, s) = fixture();
    let chapter = t.0.join("manuscript/part-one/z");
    fs::write(chapter.join("alternate.txt"), [255]).unwrap();
    let inv = s.inspect(&chapter, true).unwrap();
    assert_eq!(
        inv.nodes
            .iter()
            .filter(|n| n.kind == "chapter" || n.kind == "backmatter")
            .map(|n| n.label.as_str())
            .collect::<Vec<_>>(),
        ["Chapter 1", "Pause", "Chapter 2 — After", "Notes"]
    );
    assert!(inv.needs_separator_image);
    assert_eq!(inv.excluded.len(), 3);
    assert_eq!(inv.excluded[2].path, "manuscript/part-one/z/alternate.txt");
    assert!(inv.warnings.is_empty());
    assert_eq!(fs::read(chapter.join("alternate.txt")).unwrap(), [255]);
}

#[test]
fn invalid_manifests() {
    let (t, mut s) = fixture();
    let error = |s: &Structure| s.inspect(&t.0, false).unwrap_err().code;
    s.backmatter[0].numbered = Some(true);
    assert_eq!(error(&s), "E0101");
    s.backmatter.clear();
    s.parts[0].chapters[2].directory = "a".into();
    assert_eq!(error(&s), "E0104");
    for name in ["..", "/outside", "a/b", "a\\b", ""] {
        s.parts[0].directory = name.into();
        assert_eq!(error(&s), "E0106");
    }
    s.parts.clear();
    assert_eq!(error(&s), "E0105");
}

#[test]
fn missing_aliased_and_linked_scenes() {
    let (t, s) = fixture();
    let file = t.0.join("manuscript/part-one/z/body.txt");
    let error = || s.inspect(&t.0, false).unwrap_err().code;
    fs::remove_file(&file).unwrap();
    assert_eq!(error(), "E0103");
    symlink(Path::new("../a/body.txt"), &file).unwrap();
    assert_eq!(error(), "E0106");
    fs::remove_file(&file).unwrap();
    fs::hard_link(t.0.join("book.toml"), file).unwrap();
    assert_eq!(error(), "E0106");
}

#[test]
fn empty_and_duplicate_scene_diagnostics() {
    use novel::project::Scene;
    let (t, mut s) = fixture();
    fs::write(t.0.join("manuscript/part-one/z/body.txt"), "  \n").unwrap();
    let inv = s.inspect(&t.0, true).unwrap();
    assert_eq!(
        inv.warnings.iter().map(|d| d.code).collect::<Vec<_>>(),
        ["W0101", "W0102"]
    );
    s.parts[0].chapters[0]
        .scenes
        .push(Scene::File("body.txt".into()));
    assert_eq!(s.inspect(&t.0, false).unwrap_err().code, "E0104");
    s.parts[0].chapters[0].scenes.clear();
    assert_eq!(s.inspect(&t.0, false).unwrap_err().code, "E0105");
    s.parts[0].chapters.clear();
    assert_eq!(s.inspect(&t.0, false).unwrap_err().code, "E0105");
}

#[test]
fn directory_symlinks_are_rejected() {
    let (t, s) = fixture();
    symlink("manuscript", t.0.join("build")).unwrap();
    assert_eq!(s.inspect(&t.0, false).unwrap_err().code, "E0106");
    fs::remove_file(t.0.join("build")).unwrap();
    let base = t.0.join("manuscript/part-one");
    fs::rename(base.join("z"), base.join("hidden")).unwrap();
    symlink("hidden", base.join("z")).unwrap();
    assert_eq!(s.inspect(&t.0, false).unwrap_err().code, "E0106");
}

fn run_at(dir: &Path, args: &[&str], status: i32) -> Vec<Value> {
    let out = Command::new(env!("CARGO_BIN_EXE_rustaaja-cli"))
        .current_dir(dir)
        .env("PATH", "")
        .args(["--format", "ndjson"])
        .args(args)
        .output()
        .unwrap();
    assert_eq!(out.status.code(), Some(status), "{args:?} {out:?}");
    assert!(out.stderr.is_empty());
    let events: Vec<Value> = std::str::from_utf8(&out.stdout)
        .unwrap()
        .lines()
        .map(|line| serde_json::from_str(line).unwrap())
        .collect();
    let mut phase = None;
    for (i, e) in events.iter().enumerate() {
        assert_eq!(e["v"], 1);
        assert_eq!(e["seq"], i + 1);
        assert_eq!(e["command"], args[0]);
        match e["event"].as_str().unwrap() {
            "phase_started" => assert!(phase.replace(&e["phase"]).is_none()),
            "phase_finished" => assert_eq!(phase.take(), Some(&e["phase"])),
            "operation_started" => assert_eq!(i, 0),
            "operation_finished" => assert_eq!(i + 1, events.len()),
            _ => {}
        }
    }
    assert!(phase.is_none());
    let last = events.last().unwrap();
    assert_eq!(last["exit_code"], status);
    assert_eq!(last["success"], status == 0);
    events
}

#[test]
fn starter_and_selected_profiles() {
    let t = Temp::new();
    init(&t.0).unwrap();
    let sub = t.0.join("manuscript/part-one/chapter-one");
    let project = novel::project::Project::load(&sub).unwrap();
    assert_eq!(project.book.subtitle, "");
    assert!(!project.structure.show_part_headings());
    for name in ["epub", "odt"] {
        let r = run_at(&sub, &["validate", "--export-profile", name], 0);
        assert_eq!(r.last().unwrap()["warnings"], 2);
        assert!(
            r.iter()
                .any(|e| e["scope"] == "structure" && e["profiles"] == 1)
        );
    }
    let strict = run_at(&sub, &["validate", "--strict"], 1);
    assert_eq!(strict.last().unwrap()["errors"], 0);
    for args in [
        &["validate", "--export-profile", "paperback"][..],
        &["validate", "--all-export-profiles"],
    ] {
        let r = run_at(&sub, args, 1);
        for code in ["E0303", "E0304"] {
            assert!(r.iter().any(|e| e["code"] == code));
        }
    }
    let file = sub.join("scene-one.txt");
    fs::write(&file, [255]).unwrap();
    run_at(&sub, &["tree"], 0);
    assert!(
        run_at(&sub, &["validate"], 1)
            .iter()
            .any(|e| e["code"] == "E0201")
    );
    fs::write(&file, "A sentence.").unwrap();
    fs::write(sub.join("omitted.txt"), [255]).unwrap();
    let r = run_at(&sub, &["validate", "--strict"], 0);
    assert_eq!(r.last().unwrap()["infos"], 1);
    assert_eq!(r.iter().filter(|e| e["event"] == "excluded").count(), 1);
}

#[test]
fn actual_example_tree_and_profiles() {
    let root = Path::new("../examples/example-novel");
    let project = novel::project::Project::load(root).unwrap();
    assert!(project.structure.show_part_headings());
    assert_eq!(
        project.book.publication_date.unwrap().to_string(),
        "2027-01-01"
    );
    let r = run_at(root, &["tree"], 0);
    let chapters: Vec<_> = r
        .iter()
        .filter(|e| e["kind"] == "chapter" && e["event"] == "tree_node")
        .map(|e| (&e["label"], &e["number"]))
        .collect();
    assert_eq!(
        json!(chapters),
        json!([
            ["A Note from the Archivist", null],
            ["Chapter 1", 1],
            ["Interlude", null],
            ["Chapter 2 — The Crossing", 2],
            ["Chapter 3", 3]
        ])
    );
    assert!(
        r.iter()
            .any(|e| e["kind"] == "backmatter" && e["number"].is_null())
    );
    let r = run_at(root, &["validate", "--strict", "--all-export-profiles"], 0);
    assert!(
        r.iter()
            .any(|e| e["profiles"] == 3 && e["scenes"] == 8 && e["excluded"] == 1)
    );
}

#[test]
fn strict_metadata_and_registry() {
    let t = Temp::new();
    init(&t.0).unwrap();
    let file = t.0.join("book.toml");
    let original = fs::read_to_string(&file).unwrap();
    for (data, code) in [
        (
            "schema_version=1\nbook=[\"a\",\"b\",\"en\",\"\",\"\",\"\",\"\",2026-01-01]".into(),
            "E0101",
        ),
        (original.replace("version = 1", "version = 2"), "E0102"),
        (original.replace("version = 1", "version = \"1\""), "E0101"),
        (original.replace("Untitled", " "), "E0101"),
        (original.replace("\"en\"", "\"not_valid\""), "E0101"),
        (
            format!("{original}publication_date = 2027-01-01T10:00:00Z"),
            "E0101",
        ),
        (
            format!("{original}publication_date = \"2027-01-01\""),
            "E0101",
        ),
        (format!("{original}unexpected = true"), "E0101"),
        (format!("{original}author = \"Twice\""), "E0101"),
    ] {
        fs::write(&file, &data).unwrap();
        let r = run_at(&t.0, &["validate"], 1);
        assert!(
            r.iter()
                .any(|e| e["code"] == code && e["file"] == "book.toml"),
            "{data} {r:?}"
        );
    }
    fs::write(file, original).unwrap();
    fs::write(t.0.join("markup.toml"), "[tags.image]\nkind='block'").unwrap();
    assert!(
        run_at(&t.0, &["tree"], 1)
            .iter()
            .any(|e| e["file"] == "markup.toml")
    );
}

#[test]
fn invalid_profiles_and_assets_are_isolated() {
    let t = Temp::new();
    init(&t.0).unwrap();
    let path = t.0.join("export-profiles/check.toml");
    fs::write(t.0.join("assets/images/fake.png"), "no image").unwrap();
    symlink("../../book.toml", t.0.join("assets/images/link")).unwrap();
    for (body, code) in [
        ("[cover]\nimage='assets/images/link'", "E0106"),
        ("[cover]\nimage='assets/images/../fake.png'", "E0106"),
        ("[cover]\nimage='assets/images/fake.png'", "E0303"),
        ("[scene_separator]\nkind='image'", "E0303"),
        ("[body]\njustify=true", "E0302"),
        ("[styles.strong]\nunknown=true", "E0101"),
        ("[styles.strong]\nitalic='yes'", "E0101"),
    ] {
        fs::write(&path, format!("target='epub'\n{body}")).unwrap();
        let r = run_at(&t.0, &["validate", "--export-profile", "check"], 1);
        assert!(r.iter().any(|e| e["code"] == code), "{body} {r:?}");
    }
    run_at(&t.0, &["validate"], 0);
    run_at(&t.0, &["validate", "--export-profile", "epub"], 0);
    run_at(&t.0, &["validate", "--export-profile", "../book"], 1);
}

#[test]
fn validation_collects_scene_errors_in_order_and_skips_exclusions() {
    let t = Temp::new();
    init(&t.0).unwrap();
    let dir = t.0.join("manuscript/part-one/chapter-one");
    let structure = t.0.join("structure.toml");
    let s = fs::read_to_string(&structure).unwrap().replace(
        "[\"scene-one.txt\"]",
        "['z.txt','a.txt','missing.txt','bad.txt','image.txt']",
    );
    fs::write(
        &structure,
        format!("{s}\n[[backmatter]]\ndirectory='end'\ntitle='End'\nscenes=['end.txt']\n"),
    )
    .unwrap();
    fs::create_dir(t.0.join("backmatter/end")).unwrap();
    fs::write(t.0.join("backmatter/end/end.txt"), "bad\\q").unwrap();
    fs::write(dir.join("scene-one.txt"), "[excluded]").unwrap();
    fs::write(dir.join("z.txt"), "é🦀\r\nα[unknown]").unwrap();
    fs::write(dir.join("a.txt"), "[strong][emphasis]x[/strong]").unwrap();
    fs::write(dir.join("bad.txt"), b"a\r\n\xff").unwrap();
    fs::write(
        dir.join("image.txt"),
        "[image src=\"assets/images/nonexistent.png\" alt=\"\" /]",
    )
    .unwrap();
    fs::write(t.0.join("dedication.txt"), "[strong]end").unwrap();
    let r = run_at(&t.0, &["validate"], 1);
    let errors: Vec<_> = r.iter().filter(|e| e["severity"] == "error").collect();
    assert_eq!(
        errors
            .iter()
            .map(|e| e["code"].as_str().unwrap())
            .collect::<Vec<_>>(),
        [
            "E0202", "E0204", "E0103", "E0201", "E0303", "E0205", "E0203"
        ]
    );
    assert_eq!(errors[0]["file"], "manuscript/part-one/chapter-one/z.txt");
    assert_eq!(
        errors[0]["span"],
        json!({"start_byte":10,"end_byte":19,"start_line":2,"start_column":2,"end_line":2,"end_column":11})
    );
    assert_eq!(errors[1]["related"][0]["span"]["start_column"], 9);
    assert_eq!(errors[3]["span"]["start_byte"], 3);
    assert_eq!(errors[4]["span"]["start_line"], 1);
    assert_eq!(errors[5]["file"], "backmatter/end/end.txt");
    assert_eq!(errors[6]["file"], "dedication.txt");
    assert_eq!(r.last().unwrap()["errors"], 7);
    assert_eq!(r.last().unwrap()["infos"], 1);
    let result = novel::project::Project::load(&t.0)
        .unwrap()
        .parse_manuscript()
        .unwrap();
    assert!(result.manuscript.is_none());
}

#[test]
fn warning_is_strict_only_and_tree_ignores_syntax() {
    let t = Temp::new();
    init(&t.0).unwrap();
    let file = t.0.join("manuscript/part-one/chapter-one/scene-one.txt");
    let source = "é🦀\r\nbeta\r\n";
    fs::write(&file, source).unwrap();
    for (args, status) in [(&["validate"][..], 0), (&["validate", "--strict"][..], 1)] {
        let r = run_at(&t.0, args, status);
        let warning = r.iter().find(|e| e["code"] == "W0201").unwrap();
        assert_eq!(warning["severity"], "warning");
        assert_eq!(
            warning["span"],
            json!({"start_byte":6,"end_byte":8,"start_line":1,"start_column":3,"end_line":2,"end_column":1})
        );
        assert_eq!(r.last().unwrap()["warnings"], 1);
        assert_eq!(r.last().unwrap()["errors"], 0);
    }
    assert_eq!(fs::read_to_string(&file).unwrap(), source);
    fs::write(&file, "[unknown]").unwrap();
    run_at(&t.0, &["tree"], 0);
    run_at(&t.0, &["validate"], 1);
}

#[test]
fn images_are_checked_even_inside_custom_blocks() {
    let t = Temp::new();
    init(&t.0).unwrap();
    fs::write(t.0.join("markup.toml"), "[tags.extra]\nkind='block'\n").unwrap();
    let image = t.0.join("assets/images/chart.png");
    fs::write(
        t.0.join("dedication.txt"),
        "[extra]\n[image src=\"assets/images/chart.png\" alt=\"chart\" /]\n[/extra]",
    )
    .unwrap();
    fs::write(&image, "invalid").unwrap();
    let r = run_at(&t.0, &["validate"], 1);
    assert!(
        r.iter()
            .any(|e| e["file"] == "dedication.txt" && e["code"] == "E0303")
    );
    fs::remove_file(&image).unwrap();
    symlink("../../book.toml", &image).unwrap();
    let r = run_at(&t.0, &["validate"], 1);
    assert!(r.iter().any(|e| e["code"] == "E0106"));
    fs::remove_file(&image).unwrap();
    fs::copy("../examples/example-novel/assets/images/lantern.png", image).unwrap();
    let v = novel::project::Project::load(&t.0)
        .unwrap()
        .parse_manuscript()
        .unwrap();
    let book = v.manuscript.unwrap();
    assert_eq!(book.images.len(), 1);
    assert!(book.used_tags.contains("extra"));
    assert!(book.dedication.is_some());
}

#[test]
fn semantic_example_contains_only_registered_scenes() {
    let p = novel::project::Project::load(Path::new("../examples/example-novel")).unwrap();
    let parsed = p.parse_manuscript().unwrap();
    assert!(parsed.diagnostics.is_empty());
    let book = parsed.manuscript.unwrap();
    assert_eq!(book.scenes.len(), 8);
    assert!(book.dedication.is_some());
    assert_eq!(book.images.len(), 1);
    assert!(book.used_tags.contains("transmission"));
    assert!(book.used_tags.contains("strong"));
    assert!(book.scenes.keys().all(|p| !p.ends_with("alternate.txt")));
}

#[test]
fn unsafe_scene_link_does_not_hide_other_scene_errors() {
    let t = Temp::new();
    init(&t.0).unwrap();
    let dir = t.0.join("manuscript/part-one/chapter-one");
    let path = t.0.join("structure.toml");
    let original = fs::read_to_string(&path).unwrap();
    fs::write(
        &path,
        original.replace("scene-one.txt\"", "link.txt\", \"scene-one.txt\""),
    )
    .unwrap();
    symlink("scene-one.txt", dir.join("link.txt")).unwrap();
    fs::write(dir.join("scene-one.txt"), "[unknown]").unwrap();
    let r = run_at(&t.0, &["validate"], 1);
    let codes: Vec<_> = r.iter().filter_map(|e| e["code"].as_str()).collect();
    assert_eq!(codes, ["E0106", "E0202"]);
    run_at(&t.0, &["tree"], 1);
}

#[test]
fn build_preflight_and_selector_errors() {
    let root = Path::new("../examples/example-novel");
    for args in [
        &["build", "all", "--strict"][..],
        &["build", "epub", "--chapters", "1-3"],
        &[
            "build",
            "pdf",
            "--part",
            "manuscript/part-two",
            "--part",
            "manuscript/foreword",
        ],
        &["build", "odt", "--chapter", "manuscript/part-one/arrival"],
        &[
            "build",
            "epub",
            "--scene",
            "manuscript/part-one/arrival/illustration.txt",
        ],
    ] {
        let r = run_at(root, args, 4);
        assert_eq!(r[0]["target"], args[1]);
        let expected = "E0602";
        assert!(r.iter().any(|e| e["code"] == expected));
        assert!(!r.iter().any(|e| e["event"] == "artifact"));
    }
    for (flag, value) in [
        ("--chapters", "1-4"),
        ("--chapter", "backmatter/song"),
        ("--scene", "backmatter/song/lyrics.txt"),
        ("--part", "manuscript/part-one/"),
        ("--scene", "manuscript/part-one/arrival/alternate.txt"),
        ("--chapter", "manuscript/part-one/./arrival"),
    ] {
        let r = run_at(root, &["build", "epub", flag, value], 2);
        assert!(r.iter().any(|e| e["code"] == "E0401"));
    }
}

#[test]
fn stats_totals_and_details() {
    for (flag, kind, size) in [("--by-scene", "scene", 8), ("--by-chapter", "chapter", 6)] {
        let events = run_at(Path::new("../examples/example-novel"), &["stats", flag], 0);
        let rows: Vec<_> = events
            .iter()
            .filter(|e| e["event"] == "stats_row")
            .collect();
        assert_eq!(rows.len(), size + 4);
        assert!(
            rows[..size]
                .iter()
                .all(|e| e["kind"] == kind && e["path"].is_string())
        );
        for (row, (kind, count)) in rows[size..].iter().zip([
            ("manuscript", 118),
            ("dedication", 9),
            ("backmatter", 22),
            ("total", 149),
        ]) {
            assert_eq!(row["kind"], kind);
            assert_eq!(row["words"], count);
        }
    }
}

const FIRST: &str = "manuscript/part-one/chapter-one/scene-one.txt";
fn starter(text: &str) -> Temp {
    let t = Temp::new();
    init(&t.0).unwrap();
    fs::write(t.0.join(FIRST), text).unwrap();
    t
}

#[test]
fn complete_validation_precedes_selection() {
    let t = starter("Count [emphasis]toge[/emphasis]ther.");
    let profile = t.0.join("export-profiles/check.toml");
    let args = [
        "build",
        "epub",
        "--export-profile",
        "check",
        "--chapters",
        "1",
    ];
    fs::write(&profile, "target='epub'\n[styles.emphasis]").unwrap();
    fs::write(t.0.join("dedication.txt"), "[strong]Thanks[/strong]").unwrap();
    assert!(run_at(&t.0, &args, 1).iter().any(|e| e["code"] == "E0301"));
    let check = "target='epub'\n[styles.emphasis]\n[styles.strong]";
    fs::write(&profile, check).unwrap();
    run_at(&t.0, &args, 4);
    let rows = run_at(&t.0, &["stats"], 0);
    assert!(
        rows.iter()
            .any(|e| e["kind"] == "manuscript" && e["words"] == 2)
    );
    fs::write(
        &profile,
        format!("{check}\nfont='missing'\n[fonts.missing]\nfile='assets/fonts/absent.ttf'"),
    )
    .unwrap();
    assert!(run_at(&t.0, &args, 1).iter().any(|e| e["code"] == "E0303"));
    run_at(&t.0, &["build", "epub", "--chapters", "1"], 4);
    fs::write(t.0.join("dedication.txt"), "[unknown]").unwrap();
    let r = run_at(&t.0, &["build", "epub", "--chapters", "99"], 1);
    assert!(r.iter().any(|e| e["code"] == "E0202"));
    assert!(
        !run_at(&t.0, &["stats"], 1)
            .iter()
            .any(|e| e["event"] == "stats_row")
    );
}

fn resolved(t: &Temp) -> novel::compiler::ResolvedDocument {
    let p = novel::project::Project::load(&t.0).unwrap();
    novel::compiler::Source::read(&p)
        .unwrap()
        .compile("check", &novel::compiler::Selection::Full)
        .unwrap()
}

#[test]
fn nested_styles_restore_font_and_boolean_contexts() {
    use novel::compiler::Content;
    let t = starter("[quotation]\nA[emphasis]B[strong]C[/strong]D[/emphasis]E\n[/quotation]\n\nF");
    for name in ["DejaVuSansMono.ttf", "DejaVuSerif.ttf"] {
        fs::copy(
            format!("../examples/example-novel/assets/fonts/{name}"),
            t.0.join("assets/fonts").join(name),
        )
        .unwrap();
    }
    fs::write(
        t.0.join("export-profiles/check.toml"),
        r#"
target="epub"
[fonts.outer]
file="assets/fonts/DejaVuSansMono.ttf"
[fonts.inner]
file="assets/fonts/DejaVuSerif.ttf"
[styles.quotation]
font="outer"
underline=true
[styles.emphasis]
font="inner"
underline=false
[styles.strong]
"#,
    )
    .unwrap();
    let doc = resolved(&t);
    assert_eq!(doc.assets.len(), 2);
    assert_eq!(doc.toc.len(), 1);
    let blocks = &doc.sections[0].scenes[0].blocks;
    let styles: Vec<_> = blocks
        .iter()
        .flat_map(|b| match &b.content {
            Content::Paragraph(runs) => runs,
            _ => panic!(),
        })
        .map(|r| (r.context.style.font.as_deref(), r.context.style.underline))
        .collect();
    let outer = (Some("outer"), Some(true));
    let inner = (Some("inner"), Some(false));
    assert_eq!(styles, [outer, inner, inner, inner, outer, (None, None)]);
}

#[test]
fn punctuation_provenance_and_unrepaired_dialogue() {
    use novel::compiler::{Content, Origin};
    let raw = r#"é--... \-- \... --- .... — … “Don’t [emphasis]go[/emphasis]—”

“Still here.

"Wait--" It's"#;
    let t = starter(raw);
    let path = t.0.join("export-profiles/check.toml");
    let profile = "target='epub'\n[styles.emphasis]\n[typography]\nem_dashes=true\nellipses=true";
    fs::write(&path, profile).unwrap();
    let doc = resolved(&t);
    let mut paragraphs = vec![];
    for block in &doc.sections[0].scenes[0].blocks {
        let Content::Paragraph(runs) = &block.content else {
            panic!()
        };
        paragraphs.push(runs.iter().map(|r| r.text.as_str()).collect::<String>());
        for run in runs {
            let original = &raw[run.span.start_byte..run.span.end_byte];
            match run.origin {
                Origin::EmDash => assert_eq!(original, "--"),
                Origin::Ellipsis => assert_eq!(original, "..."),
                Origin::Protected => assert_eq!(original, format!("\\{}", run.text)),
                _ => assert_eq!(original, run.text),
            }
            if run.span.start_byte == 2 {
                assert_eq!((run.span.start_column, run.span.end_column), (2, 4));
            }
        }
    }
    assert_eq!(
        paragraphs,
        [
            "é—… -- ... —- …. — … “Don’t go—”",
            "“Still here.",
            "\"Wait—\" It's"
        ]
    );
    for name in ["smart_quotes", "smart_apostrophes"] {
        fs::write(&path, format!("{profile}\n{name}=true")).unwrap();
        for args in [
            &["validate", "--export-profile", "check"][..],
            &["build", "epub", "--export-profile", "check"],
        ] {
            assert!(
                run_at(&t.0, args, 1)
                    .iter()
                    .any(|e| e["code"] == "E0306" && e["message"].as_str().unwrap().contains(name))
            );
        }
    }
    assert_eq!(fs::read_to_string(t.0.join(FIRST)).unwrap(), raw);
}

#[test]
fn coalesce_breaks_and_reject_empty_content() {
    let t = starter("[pagebreak /]\n\nOne\n\n[pagebreak /]\n[pagebreak /]\n\nTwo\n\n[pagebreak /]");
    fs::write(t.0.join("export-profiles/check.toml"), "target='epub'").unwrap();
    let doc = resolved(&t);
    let blocks = &doc.sections[0].scenes[0].blocks;
    assert_eq!(blocks.len(), 2);
    assert!(!blocks[0].break_before);
    assert!(blocks[1].break_before);
    assert_eq!(blocks[1].explicit_breaks.len(), 2);
    for text in ["", "[pagebreak /]"] {
        fs::write(t.0.join(FIRST), text).unwrap();
        assert!(
            run_at(&t.0, &["build", "epub"], 1)
                .iter()
                .any(|e| e["code"] == "E0305")
        );
    }
}

#[test]
fn print_requires_unselected_nested_face() {
    let t = starter("Plain.");
    fs::write(
        t.0.join("dedication.txt"),
        "[emphasis][strong]Thanks[/strong][/emphasis]",
    )
    .unwrap();
    let font = "DejaVuSerif.ttf";
    fs::copy(
        format!("../examples/example-novel/assets/fonts/{font}"),
        t.0.join("assets/fonts").join(font),
    )
    .unwrap();
    let settings = fs::read_to_string(t.0.join("export-profiles/paperback.toml"))
        .unwrap()
        .replace("# isbn = \"...\"", "isbn = \"9780000000002\"")
        .replace("EBGaramond.ttf", font)
        .lines()
        .filter(|l| !l.contains("_file ="))
        .collect::<Vec<_>>()
        .join("\n");
    fs::write(t.0.join("export-profiles/paperback.toml"), settings).unwrap();
    let events = run_at(&t.0, &["build", "pdf", "--chapters", "1"], 1);
    assert!(events.iter().any(
        |e| e["code"] == "E0303" && e["message"].as_str().unwrap().contains("bold_italic_file")
    ));
}

#[test]
fn separator_assets_are_planned_only_at_rendered_boundaries() {
    use novel::project::profile::SeparatorKind;
    let t = starter("One.");
    let dir = t.0.join(FIRST).parent().unwrap().to_owned();
    for scene in ["two.txt", "three.txt"] {
        fs::write(dir.join(scene), "Next.").unwrap();
    }
    fs::write(
        t.0.join("structure.toml"),
        r#"
[[parts]]
directory="part-one"
title="Hidden"
[[parts.chapters]]
directory="chapter-one"
title="Arrival"
numbered=true
scenes=[{file="scene-one.txt",separator_after="space"},"two.txt","three.txt"]
"#,
    )
    .unwrap();
    let image = "assets/images/separator.png";
    fs::copy(
        format!("../examples/example-novel/{image}"),
        t.0.join(image),
    )
    .unwrap();
    fs::write(
        t.0.join("export-profiles/check.toml"),
        r#"
target="epub"
[headings]
chapter_label="Section"
title_separator=" / "
[scene_separator]
kind="image"
image="assets/images/separator.png"
"#,
    )
    .unwrap();
    let doc = resolved(&t);
    assert_eq!(doc.toc[0].label, "Section 1 / Arrival");
    assert_eq!(
        doc.sections[0]
            .scenes
            .iter()
            .map(|s| s.separator_after)
            .collect::<Vec<_>>(),
        [Some(SeparatorKind::Space), Some(SeparatorKind::Image), None]
    );
    assert!(doc.assets.contains(image));
    let p = novel::project::Project::load(&t.0).unwrap();
    let single = novel::compiler::Source::read(&p)
        .unwrap()
        .compile(
            "check",
            &novel::compiler::Selection::Scenes(vec![FIRST.into()]),
        )
        .unwrap();
    assert!(single.assets.is_empty());
}

const FLAGS: &str = r#"
[[parts]]
directory="draft"
title="Draft"
enabled=false
[[parts.chapters]]
directory="early"
scenes=["start.txt",{file="later.txt", enabled=false}]
[[parts]]
directory="part-one"
title="One"
[[parts.chapters]]
directory="z"
scenes=[{file="body.txt",separator_after="none"}, {file="skip.txt",enabled=false,separator_after="image"}, "last.txt"]
[[parts.chapters]]
directory="a"
enabled=false
scenes=["body.txt"]
[[parts.chapters]]
directory="b"
scenes=["body.txt"]
[[backmatter]]
directory="end"
title="End"
enabled=false
scenes=["body.txt"]
"#;

fn flags() -> Temp {
    let (t, _) = fixture();
    let draft = t.0.join("manuscript/draft/early");
    fs::create_dir_all(&draft).unwrap();
    fs::write(draft.join("start.txt"), "First").unwrap();
    fs::write(draft.join("later.txt"), "[unknown]").unwrap();
    let part = t.0.join("manuscript/part-one");
    fs::write(part.join("z/skip.txt"), [0xff]).unwrap();
    fs::write(part.join("z/last.txt"), "Last scene").unwrap();
    fs::write(part.join("a/body.txt"), "[unknown]").unwrap();
    fs::write(t.0.join("backmatter/end/body.txt"), "").unwrap();
    fs::write(t.0.join("structure.toml"), FLAGS).unwrap();
    t
}

#[test]
fn enabled_tree_stats_and_parent_toggle() {
    let t = flags();
    for active in [false, true] {
        let manifest = FLAGS.replacen("enabled=false", &format!("enabled={active}"), 1);
        let path = t.0.join("structure.toml");
        fs::write(&path, &manifest).unwrap();
        let tree = run_at(&t.0, &["tree"], 0);
        let nodes: Vec<_> = tree.iter().filter(|e| e["event"] == "tree_node").collect();
        assert!(
            nodes
                .iter()
                .all(|n| n["enabled"].is_boolean() && n["effective_enabled"].is_boolean())
        );
        assert_eq!(nodes[0]["enabled"], active);
        assert_eq!(nodes[1]["enabled"], true);
        assert_eq!(nodes[2]["effective_enabled"], active);
        assert_eq!(nodes[3]["enabled"], false);
        assert_eq!(nodes[3]["effective_enabled"], false);
        let numbers: Vec<_> = nodes
            .iter()
            .filter(|e| e["kind"] == "chapter")
            .map(|e| &e["number"])
            .collect();
        assert_eq!(
            json!(numbers),
            if active {
                json!([1, 2, null, 3])
            } else {
                json!([null, 1, null, 2])
            }
        );
        let summary = tree
            .iter()
            .find(|e| e["event"] == "phase_finished" && e["phase"] == "validate")
            .unwrap();
        assert_eq!(summary["scenes"], 8);
        assert_eq!(summary["excluded"], 2);
        let excluded: Vec<_> = tree
            .iter()
            .filter(|e| e["event"] == "excluded")
            .map(|e| &e["path"])
            .collect();
        assert_eq!(
            json!(excluded),
            json!([
                "manuscript/part-one/chapter-one",
                "manuscript/part-one/chapter-one/scene-one.txt"
            ])
        );
        for events in [
            tree,
            run_at(
                &t.0,
                &["validate", "--strict", "--export-profile", "epub"],
                0,
            ),
        ] {
            let count = if active { 4 } else { 5 };
            assert_eq!(
                events
                    .iter()
                    .filter(|e| e["code"] == "I0102" && e["severity"] == "info")
                    .count(),
                count
            );
            assert_eq!(events.iter().filter(|e| e["code"] == "I0101").count(), 2);
            assert_eq!(events.last().unwrap()["infos"], count + 2);
            assert_eq!(events.last().unwrap()["warnings"], 0);
        }
        let stats = run_at(&t.0, &["stats", "--by-scene"], 0);
        assert_eq!(
            stats
                .iter()
                .filter(|e| e["kind"] == "scene" && e["event"] == "stats_row")
                .count(),
            if active { 4 } else { 3 }
        );
        assert!(
            stats
                .iter()
                .any(|e| e["kind"] == "total" && e["words"] == if active { 5 } else { 4 })
        );
        assert_eq!(fs::read_to_string(path).unwrap(), manifest);
        assert_eq!(
            fs::read(t.0.join("manuscript/part-one/z/skip.txt")).unwrap(),
            [0xff]
        );
    }
}

#[test]
fn effective_navigation_separators_and_selection() {
    use novel::compiler::{Selection, Source};
    let t = flags();
    let p = novel::project::Project::load(&t.0).unwrap();
    let src = Source::read(&p).unwrap();
    for choice in [
        Selection::Full,
        Selection::Numbers("1-2".parse().unwrap()),
        Selection::Parts(vec!["manuscript/part-one".into()]),
    ] {
        let doc = src.compile("epub", &choice).unwrap();
        assert_eq!(doc.toc.len(), 2);
        assert!(doc.toc.iter().all(|e| e.depth == 0));
        assert_eq!(doc.sections[0].scenes.len(), 2);
        assert_eq!(doc.sections[0].scenes[0].separator_after, None);
        assert_eq!(doc.sections[1].path, "manuscript/part-one/b");
    }
    for args in [
        vec!["--part", "manuscript/draft"],
        vec!["--chapter", "manuscript/draft/early"],
        vec!["--chapter", "manuscript/part-one/a"],
        vec![
            "--scene",
            "manuscript/part-one/z/body.txt",
            "--scene",
            "manuscript/part-one/z/skip.txt",
        ],
        vec!["--chapters", "3"],
    ] {
        let mut cmd = vec!["build", "epub"];
        cmd.extend(args);
        assert!(run_at(&t.0, &cmd, 2).iter().any(|e| e["code"] == "E0401"));
    }
    fs::write(
        t.0.join("structure.toml"),
        FLAGS.replace(
            "enabled=false,separator_after",
            "enabled=true,separator_after",
        ),
    )
    .unwrap();
    let events = run_at(&t.0, &["build", "epub", "--chapters", "2"], 1);
    assert!(events.iter().any(|e| e["code"] == "E0201"));
}

#[test]
fn inactive_paths_and_schema_still_checked() {
    let t = flags();
    for (input, code) in [
        (FLAGS.replacen("enabled=false", "enabled=1", 1), "E0101"),
        (FLAGS.replace("later.txt", "start.txt"), "E0104"),
        (FLAGS.replace("later.txt", "../later.txt"), "E0106"),
        (FLAGS.replace("later.txt", "missing.txt"), "E0103"),
        (FLAGS.replace("skip.txt", "skip.md"), "E0103"),
        (FLAGS.replace("later.txt", "alias.txt"), "E0106"),
    ] {
        fs::write(t.0.join("structure.toml"), &input).unwrap();
        if input.contains("alias.txt") {
            symlink("start.txt", t.0.join("manuscript/draft/early/alias.txt")).unwrap();
        }
        assert!(
            run_at(&t.0, &["validate"], 1)
                .iter()
                .any(|e| e["code"] == code)
        );
    }
}

#[test]
fn empty_containers_and_backmatter_only_export() {
    let t = flags();
    let path = t.0.join("structure.toml");
    let empty = "[[parts]]\ndirectory='draft'\ntitle='Draft'\n";
    for child in [
        "",
        "[[parts.chapters]]\ndirectory='early'\n",
        "[[parts.chapters]]\ndirectory='early'\nenabled=false\n",
        "[[parts.chapters]]\ndirectory='early'\nscenes=[{file='start.txt', enabled=false}]\n",
    ] {
        fs::write(&path, format!("{empty}enabled=false\n{child}")).unwrap();
        run_at(&t.0, &["validate", "--strict"], 0);
        fs::write(&path, format!("{empty}{child}")).unwrap();
        assert!(
            run_at(&t.0, &["validate"], 1)
                .iter()
                .any(|e| e["code"] == "E0105")
        );
    }
    fs::write(t.0.join("backmatter/end/body.txt"), "Afterword").unwrap();
    fs::write(path,format!("{empty}enabled=false\n[[backmatter]]\ndirectory='end'\ntitle='End'\nscenes=['body.txt']")).unwrap();
    assert!(
        run_at(&t.0, &["stats"], 0)
            .iter()
            .any(|e| e["kind"] == "manuscript" && e["words"] == 0)
    );
    assert!(
        run_at(&t.0, &["build", "epub"], 1)
            .iter()
            .any(|e| e["code"] == "E0305")
    );
}

#[test]
fn override_table_checks_unused_paths_and_rejects_chains() {
    let t = starter("No artwork in this scene.");
    let dir = t.0.join("assets/images");
    for name in ["a", "b", "c"] {
        fs::copy(
            "../examples/example-novel/assets/images/lantern.png",
            dir.join(name),
        )
        .unwrap();
    }
    fs::write(dir.join("bad.png"), "plain text").unwrap();
    symlink("c", dir.join("alias")).unwrap();
    let configure = |entries: &str| {
        let fields = entries.replace('@', "assets/images/");
        fs::write(
            t.0.join("export-profiles/check.toml"),
            format!("target='epub'\n[image_overrides]\n{fields}\n"),
        )
        .unwrap();
    };
    let args = ["validate", "--export-profile", "check", "--strict"];
    configure("'@a'='@c'\n'@b'='@c'");
    run_at(&t.0, &args, 0);
    for (fields, code) in [
        ("'@a'='@b'\n'@a'='@c'", "E0101"),
        ("'@a'=true", "E0101"),
        ("'@a'='@a'", "E0302"),
        ("'@a'='@b'\n'@b'='@c'", "E0302"),
        ("'@a'='@b'\n'@b'='@a'", "E0302"),
        ("'@missing'='@b'", "E0303"),
        ("'@bad.png'='@b'", "E0303"),
        ("'@a'='@bad.png'", "E0303"),
        ("'@a'='@missing'", "E0303"),
        ("'/tmp/a'='@b'", "E0106"),
        ("'@a'='assets/fonts/file'", "E0106"),
        ("'@a'='@./b'", "E0106"),
        ("'@a'='@/b'", "E0106"),
        ("'@../images/a'='@b'", "E0106"),
        ("'@alias'='@b'", "E0106"),
        ("'@a'='@alias'", "E0106"),
    ] {
        configure(fields);
        let events = run_at(&t.0, &args, 1);
        assert!(
            events.iter().any(|e| e["code"] == code),
            "{fields}: {events:?}"
        );
    }
    run_at(&t.0, &["validate"], 0);
    run_at(&t.0, &["validate", "--export-profile", "epub"], 0);
}

#[test]
fn scene_overrides_preserve_metadata_and_independent_cover_and_separator() {
    use novel::compiler::{Content, Front};
    use novel::markup::Layout;
    let directive =
        r#"[image src="assets/images/lantern.png" width="62%" alt="Lamp" caption="A light" /]"#;
    let t = starter(directive);
    let original = "assets/images/lantern.png";
    let replacement = "assets/images/separator.png";
    for path in [original, replacement] {
        fs::copy(format!("../examples/example-novel/{path}"), t.0.join(path)).unwrap();
    }
    fs::write(t.0.join("dedication.txt"), directive).unwrap();
    fs::create_dir(t.0.join("backmatter/end")).unwrap();
    fs::write(t.0.join("backmatter/end/song.txt"), directive).unwrap();
    fs::write(t.0.join(FIRST).with_file_name("next.txt"), "Next").unwrap();
    let manifest = t.0.join("structure.toml");
    let body = fs::read_to_string(&manifest)
        .unwrap()
        .replace("\"scene-one.txt\"", "\"scene-one.txt\", \"next.txt\"");
    fs::write(
        manifest,
        format!("{body}\n[[backmatter]]\ndirectory='end'\ntitle='End'\nscenes=['song.txt']"),
    )
    .unwrap();
    fs::write(
        t.0.join("export-profiles/check.toml"),
        format!(
            "target='epub'
[cover]
image='{original}'
[scene_separator]
kind='image'
image='{original}'
[image_overrides]
'{original}'='{replacement}'"
        ),
    )
    .unwrap();
    let doc = resolved(&t);
    assert_eq!(doc.front[0], Front::Cover(original.into()));
    assert_eq!(doc.profile.scene_separator.image.as_deref(), Some(original));
    assert!(doc.assets.contains(original) && doc.assets.contains(replacement));
    for scene in [
        doc.dedication.as_ref().unwrap(),
        &doc.sections[0].scenes[0],
        &doc.sections[1].scenes[0],
    ] {
        let Content::Image(img) = &scene.blocks[0].content else {
            panic!()
        };
        assert_eq!(img.src, replacement);
        assert_eq!(img.original.as_deref(), Some(original));
        assert_eq!(img.alt, "Lamp");
        assert_eq!(
            img.layout,
            Layout::Inline {
                width: "62%".into(),
                caption: Some("A light".into())
            }
        );
    }
    fs::remove_file(t.0.join(original)).unwrap();
    for args in [
        vec!["validate"],
        vec!["validate", "--export-profile", "check"],
    ] {
        assert!(
            run_at(&t.0, &args, 1)
                .iter()
                .any(|e| e["code"] == "E0303" && e["file"] == FIRST)
        );
    }
}

#[test]
fn mapped_print_preflight_includes_unselected_active_placements_only() {
    let t = starter("Prose");
    let profile = t.0.join("export-profiles/check.toml");
    let example = Path::new("../examples/example-novel");
    fs::copy(example.join("markup.toml"), t.0.join("markup.toml")).unwrap();
    for entry in fs::read_dir(example.join("assets/fonts")).unwrap() {
        let src = entry.unwrap();
        fs::copy(src.path(), t.0.join("assets/fonts").join(src.file_name())).unwrap();
    }
    for file in ["lantern.png", "separator.png"] {
        let dest = format!("assets/images/{file}");
        fs::copy(example.join(&dest), t.0.join(dest)).unwrap();
    }
    fs::copy(
        "../examples/wanderers-journal-2/assets/images/plate-01.jpg",
        t.0.join("assets/images/low.jpg"),
    )
    .unwrap();
    let body = fs::read_to_string(example.join("export-profiles/paperback.toml")).unwrap();
    let mapped =
        format!("{body}\n[image_overrides]\n'assets/images/lantern.png'='assets/images/low.jpg'\n");
    fs::write(&profile, &mapped).unwrap();
    fs::write(
        t.0.join(FIRST).with_file_name("plate.txt"),
        r#"[image src="assets/images/lantern.png" layout="fullpage" alt="" /]"#,
    )
    .unwrap();
    let path = t.0.join("structure.toml");
    let manifest = fs::read_to_string(&path).unwrap().replace(
        "\"scene-one.txt\"",
        "\"scene-one.txt\", {file='plate.txt',enabled=false}",
    );
    fs::write(&path, &manifest).unwrap();
    let args = ["validate", "--export-profile", "check"];
    run_at(&t.0, &args, 0);
    fs::write(path, manifest.replace("enabled=false", "enabled=true")).unwrap();
    assert!(
        run_at(&t.0, &args, 1)
            .iter()
            .any(|e| e["code"] == "E0303" && e["file"] == "assets/images/low.jpg")
    );
    fs::write(&profile, format!("{mapped}\n[images]\nminimum_ppi=100")).unwrap();
    for (cmd, exit) in [
        (args.to_vec(), 0),
        (vec!["validate", "--export-profile", "check", "--strict"], 1),
    ] {
        let events = run_at(&t.0, &cmd, exit);
        assert_eq!(events.iter().filter(|e| e["code"] == "W0504").count(), 1);
        assert_eq!(events.last().unwrap()["errors"], 0);
    }
    fs::write(profile, body).unwrap();
    run_at(&t.0, &args, 0);
}

#[test]
fn whitespace_warning_reports_original_tag_and_skips_disabled_scenes() {
    let source = "Title\r\n\r\né🦀[emphasis]\u{a0}[/emphasis]end";
    let t = starter(source);
    let path = t.0.join("structure.toml");
    let manifest = fs::read_to_string(&path).unwrap().replace(
        "\"scene-one.txt\"",
        "\"scene-one.txt\", {file='draft.txt', enabled=false}",
    );
    fs::write(&path, manifest).unwrap();
    fs::write(
        t.0.join(FIRST).with_file_name("draft.txt"),
        "A[strong] [/strong]B",
    )
    .unwrap();
    for (args, status) in [(&["validate"][..], 0), (&["validate", "--strict"][..], 1)] {
        let events = run_at(&t.0, args, status);
        let warning = events.iter().find(|e| e["code"] == "W0202").unwrap();
        assert_eq!(warning["file"], FIRST);
        assert_eq!(warning["severity"], "warning");
        assert_eq!(
            warning["span"],
            json!({"start_byte":15,"end_byte":25,"start_line":3,"start_column":3,"end_line":3,"end_column":13})
        );
        assert_eq!(events.last().unwrap()["warnings"], 1);
        assert_eq!(events.last().unwrap()["errors"], 0);
    }
    assert_eq!(fs::read_to_string(t.0.join(FIRST)).unwrap(), source);
    fs::write(t.0.join(FIRST), "A[emphasis] B [/emphasis]").unwrap();
    run_at(&t.0, &["validate", "--strict"], 0);
}
