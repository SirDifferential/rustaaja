#[path = "support/print.rs"]
mod print;
#[allow(dead_code)]
mod support;
use print::print_fixture;
use serde_json::{Value, json};
use std::{
    collections::BTreeMap,
    fs,
    os::unix::fs::{PermissionsExt, symlink},
    path::Path,
    process::Command,
};
use support::Temp;
const TARGET: &str = "integration";
const PREFIX: &str = "";
const INDEX: &str = "build/.novel-outputs.json";

fn run(t: &Temp, args: &[&str], code: i32) -> Vec<Value> {
    let out = Command::new(env!("CARGO_BIN_EXE_rustaaja-cli"))
        .current_dir(&t.0)
        .env(
            "PATH",
            format!("{}:{}", t.0.display(), std::env::var("PATH").unwrap()),
        )
        .arg("--format=ndjson")
        .args(args)
        .output()
        .unwrap();
    assert_eq!(
        out.status.code(),
        Some(code),
        "{}",
        String::from_utf8_lossy(&out.stdout)
    );
    assert!(out.stderr.is_empty() && out.stdout.ends_with(b"\n"));
    let events: Vec<Value> = std::str::from_utf8(&out.stdout)
        .unwrap()
        .lines()
        .map(|l| serde_json::from_str(l).unwrap())
        .collect();
    assert_eq!(events[0]["event"], "operation_started");
    let mut phase = None;
    let mut counts = [0; 3];
    for (i, e) in events.iter().enumerate() {
        assert_eq!(e["v"], 1);
        assert_eq!(e["seq"], i + 1);
        assert_eq!(e["command"], args[0]);
        match e["event"].as_str().unwrap() {
            "operation_started" => {
                assert_eq!(i, 0);
                let target = if args[0] == "build" {
                    args.get(1)
                } else {
                    None
                };
                assert_eq!(e["target"], json!(target));
            }
            "phase_started" => assert!(phase.replace(&e["phase"]).is_none()),
            "phase_finished" => {
                assert_eq!(phase.take(), Some(&e["phase"]));
                assert!(e["success"].is_boolean());
            }
            "diagnostic" => {
                counts[match e["severity"].as_str().unwrap() {
                    "error" => 0,
                    "warning" => 1,
                    "info" => 2,
                    _ => panic!(),
                }] += 1;
                assert!(
                    e["code"].is_string()
                        && e["message"].is_string()
                        && e.get("file").is_some()
                        && e.get("span").is_some()
                );
            }
            "tree_node" => {
                assert!(e["enabled"].is_boolean() && e["effective_enabled"].is_boolean())
            }
            "stats_row" => assert!(e["words"].is_u64()),
            "artifact" => {
                assert!(e["partial"].is_boolean() && e["export_profile"].is_string());
                assert!(t.0.join(e["path"].as_str().unwrap()).is_file());
            }
            "removed" | "excluded" => assert!(e["path"].is_string()),
            "operation_finished" => {
                assert_eq!(i + 1, events.len());
                assert!(phase.is_none());
                assert_eq!(e["success"], code == 0);
                assert_eq!(e["exit_code"], code);
                for (key, n) in ["errors", "warnings", "infos"].iter().zip(counts) {
                    assert_eq!(e[*key], n);
                }
            }
            other => panic!("unexpected {other}"),
        }
    }
    assert_eq!(events.last().unwrap()["event"], "operation_finished");
    events
}

fn snapshot(path: &Path) -> BTreeMap<String, Vec<u8>> {
    fn read(path: &Path, entries: &mut BTreeMap<String, Vec<u8>>) {
        for e in fs::read_dir(path).unwrap() {
            let e = e.unwrap();
            if e.file_name() == "build" {
                continue;
            }
            if e.file_type().unwrap().is_dir() {
                read(&e.path(), entries)
            } else {
                entries.insert(e.path().display().to_string(), fs::read(e.path()).unwrap());
            }
        }
    }
    let mut result = BTreeMap::new();
    read(path, &mut result);
    result
}

fn tool(t: &Temp, name: &str, body: &str) {
    t.write(name, &format!("#!/bin/sh\n{body}\n"));
    fs::set_permissions(t.0.join(name), fs::Permissions::from_mode(0o700)).unwrap();
}

#[test]
fn full_partial_repeat_faults_and_cleanup() {
    let t = print_fixture();
    let before = snapshot(&t.0);
    let build = t.0.join("build");
    let full = ["build", "all", "--strict"];
    let result = run(&t, &full, 0);
    let targets: Vec<_> = result
        .iter()
        .filter(|e| e["event"] == "artifact")
        .map(|e| e["target"].as_str().unwrap())
        .collect();
    assert_eq!(targets, ["epub", "odt", "pdf"]);
    let good = snapshot(&build);
    assert_eq!(good.len(), 4);
    let validation = run(&t, &["validate", "--strict"], 0);
    let check = Command::new(env!("CARGO_BIN_EXE_rustaaja-cli"))
        .current_dir(&t.0)
        .args(["proofread", "--deterministic", "--active-only"])
        .output()
        .unwrap();
    assert!(check.status.success(), "{check:?}");
    assert_eq!(snapshot(&build), good);
    assert_eq!(snapshot(&t.0), before);
    assert_eq!(run(&t, &["validate", "--strict"], 0), validation);
    run(&t, &full, 0);
    assert_eq!(snapshot(&build), good);
    let partial = run(&t, &["build", "all", "--chapters", "3", "--strict"], 0);
    let artifacts: Vec<_> = partial
        .iter()
        .filter(|e| e["event"] == "artifact")
        .collect();
    assert_eq!(artifacts.len(), 3);
    for a in artifacts {
        assert_eq!(a["partial"], true);
        assert!(a["path"].as_str().unwrap().contains("-partial-"));
    }
    let index: Value = serde_json::from_slice(&fs::read(t.0.join(INDEX)).unwrap()).unwrap();
    assert_eq!(index["outputs"].as_object().unwrap().len(), 6);
    for (path, bytes) in &good {
        if !path.ends_with(".json") {
            assert_eq!(fs::read(path).unwrap(), *bytes);
        }
    }
    assert_eq!(before, snapshot(&t.0));
    let saved = snapshot(&build);
    t.write(
        "manuscript/part-one/arrival/opening.txt",
        "Changed content.",
    );
    for (name, script, code) in [
        (
            "typst",
            "if [ \"$1\" = --version ]; then echo 'typst 0.15.1'; exit 0; fi; echo unexpected; exit 1",
            3,
        ),
        ("xmllint", "echo stray-output; exit 1", 3),
    ] {
        tool(&t, name, script);
        let result = run(&t, &full, code);
        assert!(!result.iter().any(|e| e["event"] == "artifact"));
        assert_eq!(snapshot(&build), saved);
        fs::remove_file(t.0.join(name)).unwrap();
    }
    let result = run(&t, &["clean"], 0);
    assert_eq!(result.iter().filter(|e| e["event"] == "removed").count(), 7);
    assert_eq!(fs::read_dir(build).unwrap().count(), 0);
    run(&t, &["clean"], 0);
}

#[test]
fn clean_checks_every_entry_before_unlinking() {
    let t = Temp::starter("Text.");
    run(&t, &["clean"], 0);
    assert!(!t.0.join("build").exists());
    let build = t.0.join("build");
    symlink(t.0.join("manuscript"), &build).unwrap();
    run(&t, &["clean"], 1);
    fs::remove_file(&build).unwrap();
    run(&t, &["build", "odt"], 0);
    let saved = fs::read(t.0.join(INDEX)).unwrap();
    let mut manifest: Value = serde_json::from_slice(&saved).unwrap();
    let owner = json!({"profile":"zz","target":"pdf","selection":null});
    manifest["outputs"]["../book.toml"] = owner.clone();
    t.write(INDEX, &manifest.to_string());
    run(&t, &["clean"], 4);
    let entries = manifest["outputs"].as_object_mut().unwrap();
    entries.remove("../book.toml");
    entries.insert("zz.pdf".into(), owner);
    t.write(INDEX, &manifest.to_string());
    let link = build.join("zz.pdf");
    symlink(t.0.join("book.toml"), &link).unwrap();
    run(&t, &["clean"], 1);
    fs::remove_file(&link).unwrap();
    fs::hard_link(t.0.join("book.toml"), &link).unwrap();
    run(&t, &["clean"], 1);
    fs::remove_file(&link).unwrap();
    t.write("build/unrelated", "Keep me");
    run(&t, &["clean"], 4);
    assert_eq!(fs::read(build.join("unrelated")).unwrap(), b"Keep me");
    assert!(build.join("odt.odt").exists() && t.0.join("book.toml").exists());
    fs::remove_file(build.join("unrelated")).unwrap();
    fs::create_dir(build.join(".novel-stage-100")).unwrap();
    run(&t, &["clean"], 4);
    assert!(build.join("odt.odt").exists());
}

#[test]
fn io_failure_and_strict_postflight_never_replace_previous_outputs() {
    let t = print_fixture();
    run(&t, &["build", "odt"], 0);
    run(&t, &["build", "pdf"], 0);
    let build = t.0.join("build");
    let before = snapshot(&build);
    tool(
        &t,
        "xmllint",
        r#"touch index
exec /usr/bin/xmllint "$@""#,
    );
    let events = run(&t, &["build", "odt"], 4);
    assert!(
        events
            .iter()
            .any(|e| e["phase"] == "publish" && e["success"] == false)
    );
    assert_eq!(before, snapshot(&build));
    let image = "manuscript/part-one/arrival/encounter.txt";
    t.write(
        image,
        &fs::read_to_string(t.0.join(image))
            .unwrap()
            .replace("85%", "70%"),
    );
    let events = run(&t, &["build", "pdf", "--strict"], 1);
    let end = events.last().unwrap();
    assert_eq!(end["errors"], 0);
    assert_eq!(end["warnings"], 1);
    assert!(
        events
            .iter()
            .any(|e| e["phase"] == "verify" && e["success"] == false)
    );
    assert_eq!(before, snapshot(&build));
}

#[test]
fn enabled_defaults_and_disabled_draft_preserve_all_outputs() {
    let t = print_fixture();
    let full = ["build", "all", "--strict"];
    run(&t, &full, 0);
    let build = t.0.join("build");
    let expected = snapshot(&build);
    let manifest = fs::read_to_string(t.0.join("structure.toml")).unwrap();
    let amended = manifest
        .replace("[[parts]]", "[[parts]]\nenabled = true")
        .replace("[[parts.chapters]]", "[[parts.chapters]]\nenabled = true")
        .replace("[[backmatter]]", "[[backmatter]]\nenabled = true")
        .replace(
            "\"opening.txt\",",
            r#"{file = "opening.txt", enabled = true}, {file = "draft.txt", enabled = false},"#,
        );
    t.write("structure.toml", &amended);
    t.write(
        "manuscript/part-one/arrival/draft.txt",
        r#"[image src="assets/images/missing.png" /]"#,
    );
    let before = snapshot(&t.0);
    let events = run(&t, &full, 0);
    assert_eq!(events.iter().filter(|e| e["code"] == "I0102").count(), 1);
    assert_eq!(snapshot(&build), expected);
    assert_eq!(snapshot(&t.0), before);
}

fn packaged_images(file: &Path) -> Vec<Vec<u8>> {
    let list = Command::new("unzip").arg("-Z1").arg(file).output().unwrap();
    assert!(list.status.success());
    String::from_utf8(list.stdout)
        .unwrap()
        .lines()
        .filter(|name| name.ends_with(".jpg") || name.ends_with(".png"))
        .map(|name| {
            let bytes = Command::new("unzip")
                .arg("-p")
                .arg(file)
                .arg(name)
                .output()
                .unwrap();
            assert!(bytes.status.success());
            bytes.stdout
        })
        .collect()
}

#[test]
fn only_pdf_flattens_transparency_and_failed_conversion_preserves_outputs() {
    let t = print_fixture();
    let path = "assets/images/lantern.png";
    let source = include_bytes!("fixtures/transparent.png");
    fs::write(t.0.join(path), source).unwrap();
    let profile = "export-profiles/paperback.toml";
    let base = fs::read_to_string(t.0.join(profile)).unwrap();
    t.write(profile, &format!("{base}\n[images]\nminimum_ppi=20\n"));
    let before = snapshot(&t.0);
    run(&t, &["build", "all"], 0);
    assert_eq!(snapshot(&t.0), before);
    let build = t.0.join("build");
    for name in ["epub.epub", "odt.odt"] {
        let images = packaged_images(&build.join(name));
        assert!(!images.is_empty());
        assert!(images.iter().all(|bytes| bytes == source));
    }
    let good = snapshot(&build);
    tool(&t, "magick", "exit 1");
    let events = run(&t, &["build", "pdf"], 3);
    assert!(
        events
            .iter()
            .any(|e| e["code"] == "E0501" && e["file"] == path)
    );
    assert_eq!(snapshot(&build), good);
    tool(&t, "magick", "cat source-*.png");
    let events = run(&t, &["build", "pdf"], 3);
    assert!(
        events
            .iter()
            .any(|e| e["code"] == "E0502" && e["file"] == path)
    );
    assert_eq!(snapshot(&build), good);
}

#[test]
fn same_source_uses_only_the_chosen_physical_image_in_each_format() {
    let t = print_fixture();
    let pdf = t.0.join("build/paperback.pdf");
    // A direct placement of the print chart provides a byte-for-byte reference.
    run(&t, &["build", "pdf", "--strict"], 0);
    let reference = fs::read(&pdf).unwrap();
    let original = "assets/images/lantern.png";
    fs::rename(t.0.join(original), t.0.join("assets/images/print.png")).unwrap();
    fs::copy(
        "../examples/example-novel/assets/images/lantern.png",
        t.0.join(original),
    )
    .unwrap();
    fs::copy(
        "../examples/wanderers-journal-2/assets/images/plate-01.jpg",
        t.0.join("assets/images/ebook.jpg"),
    )
    .unwrap();
    for (profile, variant) in [
        ("epub", "ebook.jpg"),
        ("odt", "separator.png"),
        ("paperback", "print.png"),
    ] {
        let path = format!("export-profiles/{profile}.toml");
        let body = fs::read_to_string(t.0.join(&path))
            .unwrap()
            .replace("[cover]\nimage = \"assets/images/lantern.png\"\n", "");
        t.write(
            &path,
            &format!("{body}\n[image_overrides]\n'{original}' = 'assets/images/{variant}'\n"),
        );
    }
    let before = snapshot(&t.0);
    run(&t, &["build", "all", "--strict"], 0);
    assert!(fs::read(&pdf).unwrap() == reference);
    for (file, variant) in [("epub.epub", "ebook.jpg"), ("odt.odt", "separator.png")] {
        let images = packaged_images(&t.0.join("build").join(file));
        assert_eq!(images.len(), 1);
        assert!(images[0] == fs::read(t.0.join("assets/images").join(variant)).unwrap());
    }
    let excerpt = run(&t, &["build", "odt", "--chapters", "3"], 0);
    let artifact = excerpt.iter().find(|e| e["event"] == "artifact").unwrap();
    assert!(packaged_images(&t.0.join(artifact["path"].as_str().unwrap())).is_empty());
    assert_eq!(snapshot(&t.0), before);
    let good = snapshot(&t.0.join("build"));
    fs::remove_file(t.0.join("assets/images/ebook.jpg")).unwrap();
    let failed = run(&t, &["build", "all"], 1);
    assert!(failed.iter().any(|e| e["code"] == "E0303"
        && e["file"] == "assets/images/ebook.jpg"
        && e["message"].as_str().unwrap().contains(original)));
    assert_eq!(snapshot(&t.0.join("build")), good);
}

// These are real producer snapshots for replay by the future GUI client.
// Compare JSON values so object key order is immaterial.
#[test]
fn cli_v1_replay_streams() {
    let t = Temp::starter("First scene.");
    let first = "manuscript/part-one/chapter-one/scene-one.txt";
    let second = "manuscript/part-one/chapter-one/café two.txt";
    fs::create_dir(t.0.join("manuscript/part-one/draft")).unwrap();
    t.write("manuscript/part-one/draft/draft.txt", "[unknown]");
    t.write("manuscript/part-one/chapter-one/extra.txt", "[unknown]");
    t.write(second, "Second scene.");
    t.write(
        "structure.toml",
        r#"[[parts]]
directory="part-one"
title="Harbor"
[[parts.chapters]]
directory="chapter-one"
scenes=["scene-one.txt","café two.txt"]
[[parts.chapters]]
directory="draft"
enabled=false
scenes=["draft.txt"]
"#,
    );
    let check = |args: &[&str], code, capture: &str| {
        assert!(capture.ends_with('\n'));
        let expected: Vec<Value> = capture
            .lines()
            .map(|line| serde_json::from_str(line).unwrap())
            .collect();
        assert_eq!(run(&t, args, code), expected, "{args:?}");
    };
    check(&["tree"], 0, include_str!("fixtures/cli-v1/tree.ndjson"));
    check(
        &["stats", "--by-scene"],
        0,
        include_str!("fixtures/cli-v1/stats.ndjson"),
    );
    check(
        &["build", "odt", "--export-profile", "odt", "--strict"],
        0,
        include_str!("fixtures/cli-v1/full.ndjson"),
    );
    let excerpt = ["build", "odt", "--scene", second];
    check(&excerpt, 0, include_str!("fixtures/cli-v1/partial.ndjson"));
    let profile = ["validate", "--export-profile", "odt", "--strict"];
    run(&t, &profile, 0);
    t.write(first, "é🦀[emphasis] [/emphasis]end");
    check(&profile, 1, include_str!("fixtures/cli-v1/strict.ndjson"));
    // The tree is still valid, but the prior validation no longer applies.
    check(&["tree"], 0, include_str!("fixtures/cli-v1/tree.ndjson"));
    let before = snapshot(&t.0.join("build"));
    t.write(first, "[unknown]");
    let failed = run(&t, &excerpt, 1);
    assert!(
        failed
            .iter()
            .any(|e| e["file"] == first && e["code"] == "E0202")
    );
    assert!(!failed.iter().any(|e| e["event"] == "artifact"));
    assert_eq!(snapshot(&t.0.join("build")), before);
}
