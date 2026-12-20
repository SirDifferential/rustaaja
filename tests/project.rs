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
            .join("target")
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
        Command::new(env!("CARGO_BIN_EXE_novel"))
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
        "/build/\n"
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
    let out = Command::new(env!("CARGO_BIN_EXE_novel"))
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
    let root = Path::new("examples/example-novel");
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
    fs::copy("examples/example-novel/assets/images/lantern.png", image).unwrap();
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
    let p = novel::project::Project::load(Path::new("examples/example-novel")).unwrap();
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
