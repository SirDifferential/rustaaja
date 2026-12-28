#[allow(dead_code)]
mod support;
use serde_json::Value;
use std::{fs, process::Command};
use support::Temp;
const TARGET: &str = "deterministic";
const PREFIX: &str = "";
const SCENE: &str = "manuscript/part-one/chapter-one/scene-one.txt";

fn run(t: &Temp, args: &[&str], code: i32) -> Value {
    let output = Command::new(env!("CARGO_BIN_EXE_rustaaja-cli"))
        .current_dir(&t.0)
        .env("XDG_CONFIG_HOME", &t.0)
        .env("XDG_STATE_HOME", &t.0)
        .args(["proofread", "--deterministic", "--json"])
        .args(args)
        .output()
        .unwrap();
    assert_eq!(output.status.code(), Some(code), "{output:?}");
    serde_json::from_slice(&output.stdout).unwrap()
}

#[test]
fn repeatable_read_only_locations_and_hidden_markup() {
    let text = "é [emphasis]the[/emphasis] the. the the.\r\n\r\n[image src=\"assets/images/b.jpg\" layout=\"fullpage\" alt=\"the the,,\" /]\r\n\r\nΩ,,";
    let t = Temp::starter(text);
    let a = run(&t, &[], 0);
    assert_eq!(a, run(&t, &["--scene", SCENE], 0));
    assert_eq!(a["version"], 1);
    assert_eq!(a["mode"], "deterministic");
    let scene = &a["scenes"][0];
    assert_eq!(scene["revision"].as_str().unwrap().len(), 64);
    let hits = scene["findings"].as_array().unwrap();
    assert_eq!(hits.len(), 3);
    for f in &hits[..2] {
        assert_eq!(f["quote"], "the the");
        assert_eq!(f["rule"], "repeated-article");
        assert_eq!(f["confidence"], "likely");
    }
    let f = &hits[0];
    assert_eq!(f["line"], 1);
    assert_eq!(f["column"], 13);
    assert_eq!(
        &text[f["start_byte"].as_u64().unwrap() as usize..f["end_byte"].as_u64().unwrap() as usize],
        "the[/emphasis] the"
    );
    assert_eq!(hits[2]["line"], 5);
    assert_eq!(hits[2]["column"], 2);
    assert_eq!(hits[2]["rule"], "repeated-punctuation");
    assert_eq!(fs::read_to_string(t.0.join(SCENE)).unwrap(), text);
    assert!(!t.0.join("rustaaja").exists());
}

#[test]
fn repeats_and_punctuation_distinguish_ambiguous_cases() {
    let t = Temp::starter(
        "had had. that that. very very. I-I. α, α. ... … !? !!! ?? —\n\nto to. An an. .. ;; ::",
    );
    let v = run(&t, &[], 0);
    let hits = v["scenes"][0]["findings"].as_array().unwrap();
    assert_eq!(hits.len(), 8);
    assert!(
        hits[..3]
            .iter()
            .all(|f| f["rule"] == "repeated-word" && f["confidence"] == "review")
    );
    assert_eq!(hits[3]["confidence"], "likely");
    assert_eq!(hits[4]["rule"], "repeated-article");
    assert!(
        hits[5..]
            .iter()
            .all(|f| f["rule"] == "repeated-punctuation")
    );
}

#[test]
fn apostrophe_only_is_always_checked() {
    let t = Temp::starter("Aurochs's, Aurochs’s, Aurochs', Aurochs’, cats’, cat’s, ‘Aurochs’");
    let v = run(&t, &[], 0);
    assert_eq!(v["possessive_style"], "apostrophe-only");
    let hits = v["scenes"][0]["findings"].as_array().unwrap();
    assert_eq!(hits.len(), 2);
    for (f, word) in hits.iter().zip(["Aurochs's", "Aurochs’s"]) {
        assert_eq!(f["rule"], "possessive-style");
        assert_eq!(f["quote"], word);
        assert_eq!(f["confidence"], "review");
    }
    let external = Command::new(env!("CARGO_BIN_EXE_rustaaja-cli"))
        .arg("--project")
        .arg(&t.0)
        .args(["proofread", "--deterministic", "--json"])
        .output()
        .unwrap();
    assert!(external.status.success());
    assert_eq!(
        serde_json::from_slice::<Value>(&external.stdout).unwrap(),
        v
    );
}

#[test]
fn continued_nested_and_unmatched_quotes() {
    let t =
        Temp::starter("“α ‘β’\n\n“γ.”\n\n\"α 'β'\n\n\"γ.\"\n\nit’s don't Aurochs' ’tis ’90 ’Twas");
    assert_eq!(run(&t, &[], 0)["findings"], 0);
    for text in ["“α", "β”", "\"α", "‘β", "α’", "“α ‘β”", "“α\n\n“β"] {
        t.write(SCENE, text);
        let v = run(&t, &[], 0);
        assert!(v["findings"].as_u64().unwrap() > 0, "{text}");
        assert_eq!(v["scenes"][0]["findings"][0]["rule"], "quotation-balance");
    }
}

#[test]
fn partial_coverage_and_no_model_settings() {
    let t = Temp::starter("a a");
    t.write("manuscript/draft.txt", "[invalid]");
    let v = run(&t, &[], 3);
    assert_eq!(v["status"], "partial");
    assert_eq!(v["checked"], 1);
    assert_eq!(v["total"], 2);
    assert_eq!(v["findings"], 1);
    assert!(v["scenes"][1]["error"].is_string());
    let v = run(&t, &["--active-only"], 0);
    assert_eq!(v["status"], "complete");
    assert_eq!(v["total"], 1);
    let out = Command::new(env!("CARGO_BIN_EXE_rustaaja-cli"))
        .current_dir(&t.0)
        .args(["proofread", "--deterministic", "--model", "/missing"])
        .output()
        .unwrap();
    assert_eq!(out.status.code(), Some(2));
}
