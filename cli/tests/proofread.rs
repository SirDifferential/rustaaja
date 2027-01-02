use std::process::Command;

#[test]
fn command_is_opt_in() {
    let output = Command::new(env!("CARGO_BIN_EXE_rustaaja-cli"))
        .args([
            "--project",
            "/does/not/exist",
            "proofread",
            "--capabilities",
        ])
        .output()
        .unwrap();
    assert_eq!(
        output.status.success(),
        cfg!(feature = "local-proofreading")
    );
    if output.status.success() {
        let value: serde_json::Value = serde_json::from_slice(&output.stdout).unwrap();
        assert_eq!(value["version"], 1);
        assert_eq!(value["groups"].as_array().unwrap().len(), 6);
    }
}

#[cfg(feature = "local-proofreading")]
mod enabled {
    use serde_json::{Value, json};
    use std::{
        fs,
        io::{BufRead, BufReader, Read, Write},
        os::unix::{
            fs::{MetadataExt, PermissionsExt},
            net::UnixListener,
        },
        path::{Path, PathBuf},
        process::Command,
        sync::atomic::{AtomicUsize, Ordering},
    };

    const SCENE: &str = "manuscript/part-one/chapter-one/scene-one.txt";
    const SAMPLE: &str = "é [emphasis]the[/emphasis] the.\r\n\r\nΩ.";
    struct Fixture(PathBuf);
    impl Drop for Fixture {
        fn drop(&mut self) {
            fs::remove_file(Self::launcher(&self.0)).unwrap();
            fs::remove_dir_all(&self.0).unwrap();
        }
    }
    impl Fixture {
        fn new(mode: &str) -> Self {
            static NEXT: AtomicUsize = AtomicUsize::new(0);
            let dir = std::env::temp_dir().join(format!(
                "proofread-{}-{}",
                std::process::id(),
                NEXT.fetch_add(1, Ordering::Relaxed)
            ));
            fs::create_dir(&dir).unwrap();
            let book = dir.join("book");
            novel::project::init(&book).unwrap();
            fs::write(book.join(SCENE), SAMPLE).unwrap();
            for name in ["screen", "verify"] {
                fs::write(dir.join(name), b"GGUF").unwrap();
            }
            // /tmp may be noexec. Place the launcher beside the test binary.
            let launcher = Self::launcher(&dir);
            fs::write(
                &launcher,
                format!(
                    r#"#!/bin/sh
export MODE={mode}
export MODEL="$2"
if [ "$MODE" = night-oom ]; then
  while [ "$1" != "--gpu-layers" ] && [ "$#" -gt 0 ]; do shift; done
  [ "$2" = 0 ] || exit 137
fi
exec "$(dirname "$0")/{}" --ignored --exact enabled::worker
"#,
                    std::env::current_exe()
                        .unwrap()
                        .file_name()
                        .unwrap()
                        .to_str()
                        .unwrap()
                ),
            )
            .unwrap();
            fs::set_permissions(&launcher, fs::Permissions::from_mode(0o700)).unwrap();
            fs::create_dir(dir.join("rustaaja")).unwrap();
            fs::write(dir.join("rustaaja/proofreading.toml"),format!("server = {launcher:?}\nmodel = {:?}\ngpu_layers = \"auto\"\nverifier_model = {:?}\nverifier_gpu_layers = \"16\"\n",dir.join("screen"),dir.join("verify"))).unwrap();
            Self(dir)
        }
        fn launcher(dir: &Path) -> PathBuf {
            std::env::current_exe()
                .unwrap()
                .with_file_name(dir.file_name().unwrap())
        }
        fn command(&self, args: &[&str]) -> Command {
            let mut command = Command::new(env!("CARGO_BIN_EXE_rustaaja-cli"));
            command
                .env("XDG_CONFIG_HOME", &self.0)
                .env("XDG_STATE_HOME", &self.0)
                .env("TMPDIR", &self.0)
                .arg("--project")
                .arg(self.0.join("book"))
                .args(["proofread", "--json"])
                .args(args);
            command
        }
        fn run(&self, args: &[&str], code: i32) -> Value {
            let out = self.command(args).output().unwrap();
            assert_eq!(out.status.code(), Some(code), "{out:?}");
            if out.stdout.is_empty() {
                Value::Null
            } else {
                serde_json::from_slice(&out.stdout).unwrap()
            }
        }
        fn review(&self, args: &[&str], success: bool) -> Value {
            let out = Command::new(env!("CARGO_BIN_EXE_rustaaja-cli"))
                .env("XDG_STATE_HOME", &self.0)
                .arg("--project")
                .arg(self.0.join("book"))
                .args(["proofread", "review"])
                .args(args)
                .output()
                .unwrap();
            assert_eq!(out.status.success(), success, "{out:?}");
            if success {
                serde_json::from_slice(&out.stdout).unwrap()
            } else {
                Value::Null
            }
        }
        fn id(&self) -> String {
            let path = fs::read_dir(self.0.join("rustaaja/proofreading"))
                .unwrap()
                .next()
                .unwrap()
                .unwrap()
                .path();
            assert_eq!(
                fs::metadata(path.join("report.json")).unwrap().mode() & 0o777,
                0o600
            );
            path.file_name().unwrap().to_str().unwrap().to_owned()
        }
    }

    #[test]
    #[ignore = "private test worker"]
    fn worker() {
        let Ok(mode) = std::env::var("MODE") else {
            return;
        };
        let model = PathBuf::from(std::env::var_os("MODEL").unwrap());
        let root = model.parent().unwrap();
        let listener = UnixListener::bind("worker.sock").unwrap();
        for stream in listener.incoming() {
            let mut stream = stream.unwrap();
            let mut reader = BufReader::new(&stream);
            let mut route = String::new();
            reader.read_line(&mut route).unwrap();
            let mut size = 0;
            loop {
                let mut header = String::new();
                reader.read_line(&mut header).unwrap();
                if header == "\r\n" {
                    break;
                }
                if let Some(len) = header.to_lowercase().strip_prefix("content-length: ") {
                    size = len.trim().parse().unwrap();
                }
            }
            let mut data = vec![0; size];
            reader.read_exact(&mut data).unwrap();
            let content = if route.starts_with("GET /health ") {
                json!({"status":"ok"})
            } else if route.starts_with("POST /apply-template ") {
                json!({"prompt":String::from_utf8(data).unwrap()})
            } else if route.starts_with("POST /tokenize ") {
                if mode == "night-full-context"
                    && String::from_utf8_lossy(&data).contains("Accepted spellings")
                {
                    fs::write(root.join("hints-overflow"), "").unwrap();
                    json!({"tokens":vec![1;2048]})
                } else {
                    json!({"tokens":[1,2]})
                }
            } else {
                assert!(route.starts_with("POST /v1/chat/completions "));
                let req: Value = serde_json::from_slice(&data).unwrap();
                assert_eq!(req["cache_prompt"], false);
                assert_eq!(req["messages"].as_array().unwrap().len(), 2);
                let user = req["messages"][1]["content"].as_str().unwrap();
                assert!(!user.contains("[emphasis]"));
                let system = req["messages"][0]["content"].as_str().unwrap();
                if req.get("grammar").is_none() || system.contains("clause separators") {
                    assert!(system.contains("Never check quotation mark balance"));
                }
                if mode == "night-full-context" {
                    assert!(!user.contains("Accepted spellings"));
                    if req.get("response_format").is_some() {
                        assert!(user.starts_with("Before:"));
                    }
                }
                if mode.ends_with("hints") {
                    assert!(!user.contains("UnusedEntry"));
                    if req.get("grammar").is_none() {
                        assert!(user.starts_with("Accepted spellings only (still check grammar and possessives): é, the\n"));
                    } else {
                        assert!(!user.contains("Accepted spellings"));
                    }
                }
                let response = if root.join("audit-only").exists() {
                    assert!(model.ends_with("verify"));
                    assert_eq!(req["response_format"]["json_schema"]["name"], "audit");
                    let payload: Value = serde_json::from_str(user).unwrap();
                    assert_eq!(payload["target"], "é the the.");
                    assert_eq!(payload["flagged"], "the the");
                    assert!(!user.contains("decision") && !user.contains("addressed"));
                    fs::OpenOptions::new()
                        .create(true)
                        .append(true)
                        .open(root.join("calls"))
                        .unwrap()
                        .write_all(b"x")
                        .unwrap();
                    if mode == "night-audit-invalid" {
                        r#"{"evidence":"absent","reason":"test","verdict":"VALID_AS_WRITTEN"}"#
                    } else if system.contains("Adjacent duplicate articles") {
                        if mode == "night-audit-cancel" && !root.join("ok").exists() {
                            fs::write(root.join("waiting"), "").unwrap();
                            std::thread::sleep(std::time::Duration::from_secs(8));
                        }
                        r#"{"evidence":"the the","reason":"adjacent articles","verdict":"POSSIBLE_ERROR"}"#
                    } else {
                        r#"{"evidence":"the the","reason":"possible repetition","verdict":"VALID_AS_WRITTEN"}"#
                    }
                } else if mode.starts_with("night") {
                    if user == "1: the the" {
                        if mode == "night-blind" { "0" } else { "1" }
                    } else if user == "1: the" {
                        "0"
                    } else if req.get("response_format").is_some() {
                        assert!(model.ends_with("verify"));
                        assert!(user.contains("Target: é the the."));
                        if mode == "night-cancel" && !root.join("ok").exists() {
                            fs::write(root.join("waiting"), "").unwrap();
                            std::thread::sleep(std::time::Duration::from_secs(10));
                        }
                        if mode == "night-second" {
                            r#"{"findings":[{"check":"repeated-word","quote":"the the","uncertain":false},{"check":"repeated-article","quote":"the the","uncertain":false}]}"#
                        } else if mode == "night-mixed" {
                            r#"{"findings":[{"check":"repeated-article","quote":"the the","uncertain":true},{"check":"repeated-article","quote":"absent","uncertain":false}]}"#
                        } else {
                            r#"{"findings":[{"check":"repeated-article","quote":"the the","uncertain":false},{"check":"repeated-article","quote":"the the","uncertain":true}]}"#
                        }
                    } else {
                        assert!(model.ends_with("screen"));
                        if mode == "night-stall" {
                            std::thread::sleep(std::time::Duration::from_secs(10));
                        }
                        if mode == "night-restart"
                            && fs::File::create_new(root.join("crashed")).is_ok()
                        {
                            std::process::exit(7)
                        }
                        if mode == "night-changed"
                            && fs::File::create_new(root.join("changed")).is_ok()
                        {
                            fs::write(root.join("book").join(SCENE), "Ω").unwrap();
                        }
                        if mode == "night-second" && req["seed"] == 42
                            || mode == "night-clean"
                            || user == "1: Ω"
                        {
                            "0"
                        } else {
                            "1"
                        }
                    }
                } else if model.ends_with("screen") {
                    if mode == "interrupt" {
                        // A second screening request would repeat checkpointed work.
                        fs::File::create_new(root.join("screened")).unwrap();
                    }
                    assert_eq!(req["max_tokens"], 384);
                    assert!(req["grammar"].is_string());
                    assert!(user.starts_with("1: "));
                    match mode.as_str() {
                        "stale" => {
                            fs::write(root.join("book").join(SCENE), "Ω").unwrap();
                            "0"
                        }
                        "split" => {
                            assert!(user.len() < 9000);
                            "0"
                        }
                        "clean" => "0",
                        _ => "1",
                    }
                } else {
                    assert!(model.ends_with("verify"));
                    assert_eq!(req["max_tokens"], 64);
                    assert!(req.get("grammar").is_none());
                    assert!(user.contains("Target: é the the."));
                    if mode == "interrupt" && !root.join("ok").exists() {
                        fs::write(root.join("waiting"), "").unwrap();
                        std::thread::sleep(std::time::Duration::from_secs(15));
                    }
                    if mode == "crash" && !root.join("ok").exists() {
                        std::process::exit(5);
                    }
                    if mode == "invalid" || user.starts_with("Before:") {
                        "Ω"
                    } else {
                        "the the"
                    }
                };
                json!({"choices":[{"finish_reason":"stop","message":{"content":response}}],
                    "usage":{"prompt_tokens":50,"completion_tokens":2}})
            };
            let body = content.to_string();
            write!(stream,"HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{}",body.len(),body).unwrap();
        }
    }

    #[test]
    fn grouped_screen_fresh_verifier_retry_and_source_mapping() {
        let f = Fixture::new("ok");
        let value = f.run(&[], 0);
        let s = &value["scenes"][0];
        assert_eq!(s["groups_done"], 6);
        assert_eq!(s["retries"], 1);
        assert_eq!(s["candidates"]["0"], json!([0, 1, 2, 3, 4, 5]));
        let findings = s["findings"].as_array().unwrap();
        assert_eq!(findings.len(), 1);
        let hit = &findings[0];
        assert_eq!(hit["line"], 1);
        assert_eq!(hit["column"], 13);
        assert_eq!(hit["quote"], "the the");
        assert_eq!(
            &SAMPLE[hit["start_byte"].as_u64().unwrap() as usize
                ..hit["end_byte"].as_u64().unwrap() as usize],
            "the[/emphasis] the"
        );
        assert!(!value.to_string().contains("Ω"));
        assert_eq!(
            fs::read_to_string(f.0.join("book").join(SCENE)).unwrap(),
            SAMPLE
        );
        assert_eq!(f.run(&["--status", &f.id()], 0), value);
    }

    #[test]
    fn reverify_uses_saved_occurrences_and_never_rescreens() {
        let f = Fixture::new("night-replay");
        let mut report = f.run(&["--overnight"], 0);
        let id = f.id();
        let dir = f.0.join("rustaaja/proofreading").join(&id);
        let mut hit = report["scenes"][0]["findings"][0].clone();
        hit["uncertain"] = json!(true);
        let mut mismatch = hit.clone();
        mismatch["start_byte"] = json!(1);
        report["scenes"][0]["findings"] = json!([hit, hit, hit, hit, mismatch]);
        let raw = report.to_string();
        fs::write(dir.join("report.json"), &raw).unwrap();
        for (index, decision) in ["correct", "false-positive", "intentional"]
            .iter()
            .enumerate()
        {
            let show = f.review(&["show", &id], true);
            f.review(
                &[
                    "classify",
                    &id,
                    show["token"].as_str().unwrap(),
                    &index.to_string(),
                    decision,
                ],
                true,
            );
        }
        let show = f.review(&["show", &id], true);
        f.review(
            &["resolve", &id, show["token"].as_str().unwrap(), "0"],
            true,
        );
        let state = fs::read(dir.join("review.json")).unwrap();
        fs::write(f.0.join("audit-only"), "").unwrap();
        fs::remove_file(f.0.join("screen")).unwrap();
        {
            use std::os::fd::AsRawFd;
            let lock = fs::File::open(&dir).unwrap();
            // SAFETY: the test owns this directory handle for the duration of the request.
            assert_eq!(unsafe { libc::flock(lock.as_raw_fd(), libc::LOCK_EX) }, 0);
            f.run(&["--reverify", &id], 2);
        }
        f.run(&["--reverify", &id, "--overnight"], 2);
        let value = f.run(&["--reverify", &id], 0);
        assert_eq!(value["total"], 10);
        let experiment = value["id"].as_str().unwrap();
        let output =
            f.0.join("rustaaja/reverification")
                .join(experiment)
                .join("experiment.json");
        assert_eq!(fs::metadata(&output).unwrap().mode() & 0o777, 0o600);
        assert_eq!(
            value["comparison"]["baseline"]["overall"]["correct"]["retained"],
            1
        );
        assert_eq!(
            value["comparison"]["generic"]["overall"]["correct"]["dismissed"],
            1
        );
        assert_eq!(
            value["comparison"]["generic"]["lost"][0]["occurrence"]["duplicate"],
            0
        );
        let check = &value["comparison"]["specific"]["checks"]["repeated-article"];
        assert_eq!(check["correct"]["retained"], 1);
        assert_eq!(check["false_positive"]["dismissed"], 0);
        assert_eq!(check["intentional"]["retained"], 1);
        assert_eq!(check["undecided"]["retained"], 1);
        assert_eq!(check["undecided"]["skipped"], 1);
        assert_eq!(
            value["comparison"]["specific"]["paired"]["undecided"]["total"],
            1
        );
        assert_eq!(value["results"][8]["attempts"], 0);
        assert_eq!(
            f.review(&["list"], true)["runs"].as_array().unwrap().len(),
            1
        );
        f.run(
            &[
                "--reverify",
                &id,
                "--resume",
                experiment,
                "--verifier-gpu-layers",
                "0",
            ],
            2,
        );
        let again = f.run(&["--reverify", &id, "--resume", experiment], 0);
        assert_eq!(again["results"], value["results"]);
        assert_eq!(fs::read_to_string(f.0.join("calls")).unwrap(), "xxxxxxxx");
        assert_eq!(fs::read(dir.join("review.json")).unwrap(), state);
        assert_eq!(fs::read_to_string(dir.join("report.json")).unwrap(), raw);
        assert_eq!(
            fs::read_to_string(f.0.join("book").join(SCENE)).unwrap(),
            SAMPLE
        );
        let loose = f.0.join("report.json");
        fs::copy(dir.join("report.json"), &loose).unwrap();
        let unlinked = f.run(&["--reverify", loose.to_str().unwrap()], 0);
        assert!(unlinked["comparison"]["generic"]["overall"]["retention_percent"].is_null());
        fs::write(f.0.join("book").join(SCENE), "Ω").unwrap();
        f.run(&["--reverify", &id, "--resume", experiment], 2);
        let stale = f.run(&["--reverify", &id], 0);
        assert_eq!(
            stale["comparison"]["generic"]["overall"]["correct"]["skipped"],
            1
        );
        assert!(stale["comparison"]["generic"]["overall"]["retention_percent"].is_null());
    }

    #[test]
    fn reverify_interrupts_between_verdicts() {
        let f = Fixture::new("night-audit-cancel");
        f.run(&["--overnight"], 0);
        let id = f.id();
        fs::write(f.0.join("audit-only"), "").unwrap();
        let child = f
            .command(&["--reverify", &id])
            .stdout(std::process::Stdio::piped())
            .spawn()
            .unwrap();
        for _ in 0..400 {
            if f.0.join("waiting").exists() {
                break;
            }
            std::thread::sleep(std::time::Duration::from_millis(10));
        }
        // SAFETY: send a cancellation request to the owned child.
        unsafe {
            libc::kill(child.id() as i32, libc::SIGINT);
        }
        let out = child.wait_with_output().unwrap();
        assert_eq!(out.status.code(), Some(130));
        let partial: Value = serde_json::from_slice(&out.stdout).unwrap();
        assert_eq!(partial["results"].as_array().unwrap().len(), 1);
        assert!(partial["comparison"].is_null());
        fs::write(f.0.join("ok"), "").unwrap();
        let resumed = f.run(
            &[
                "--reverify",
                &id,
                "--resume",
                partial["id"].as_str().unwrap(),
            ],
            0,
        );
        assert_eq!(resumed["results"][0], partial["results"][0]);
        assert_eq!(resumed["status"], "complete");
        assert_eq!(fs::read_to_string(f.0.join("calls")).unwrap(), "xxx");
    }

    #[test]
    fn reverify_rejects_invented_evidence() {
        let f = Fixture::new("night-audit-invalid");
        f.run(&["--overnight"], 0);
        fs::write(f.0.join("audit-only"), "").unwrap();
        let value = f.run(&["--reverify", &f.id()], 0);
        let score = &value["comparison"]["specific"]["overall"]["undecided"];
        assert_eq!(score["failed"], 1);
        assert_eq!(score["judged"], 0);
        assert_eq!(score["dismissed"], 0);
    }

    // Keep PATH limited to the fixture. Even a broken test cannot invoke a real account.
    struct FakeCodex(PathBuf);
    impl Drop for FakeCodex {
        fn drop(&mut self) {
            let _ = fs::remove_dir_all(&self.0);
        }
    }
    impl FakeCodex {
        fn new(f: &Fixture) -> Self {
            let dir = Fixture::launcher(&f.0).with_extension("fake");
            fs::create_dir(&dir).unwrap();
            let exe = dir.join("codex");
            std::os::unix::fs::symlink("/usr/bin/sha256sum", dir.join("sha256sum")).unwrap();
            fs::write(&exe,r#"#!/bin/sh
set -eu
[ "$1" = exec ]
[ ! -e book.toml ]
case "$*" in *--ephemeral*--ignore-user-config*--sandbox*read-only*--json*--output-schema*openai*) ;; *) exit 9;; esac
case "$*" in *"the the"*) exit 7;; esac
input=$(/bin/cat)
case "$input" in *emphasis*|*manuscript/*|*scene-one.txt*) exit 8;; esac
echo called >> "$XDG_STATE_HOME/calls"
echo '{"type":"thread.started"}'
echo '{"type":"turn.started"}'
case "$FAKE" in
punctuation)
  case "$input" in *"Missing or misplaced commas"*) exit 11;; esac
  case "$input" in *"mechanical punctuation errors"*"speech tag"*"Skip comma advice"*"direct address"*) ;; *) exit 12;; esac
  echo '{"type":"item.completed","item":{"type":"agent_message","text":"{\"findings\":[{\"id\":1,\"check\":\"punctuation\",\"quote\":\"the the.\",\"uncertain\":true}]}"}}';;
fail) echo sensitive >&2; exit 1;;
tool) echo '{"type":"item.completed","item":{"type":"command_execution"}}';;
bad) echo '{"type":"item.completed","item":{"type":"agent_message","text":"malformed"}}';;
clean) echo '{"type":"item.completed","item":{"type":"agent_message","text":"{\"findings\":[]}"}}';;
*) case "$input" in *"é the the."*) ;; *) exit 10;; esac
echo '{"type":"item.completed","item":{"type":"agent_message","text":"{\"findings\":[{\"id\":1,\"check\":\"repeated-article\",\"quote\":\"the the\",\"uncertain\":false}]}"}}';;
esac
echo '{"type":"turn.completed"}'
"#).unwrap();
            fs::set_permissions(exe, fs::Permissions::from_mode(0o700)).unwrap();
            Self(dir)
        }
        fn run(&self, f: &Fixture, args: &[&str], mode: &str, code: i32) -> Value {
            let out = f
                .command(args)
                .env("PATH", &self.0)
                .env("FAKE", mode)
                .output()
                .unwrap();
            assert_eq!(out.status.code(), Some(code), "{out:?}");
            assert!(!String::from_utf8_lossy(&out.stderr).contains("sensitive"));
            if out.stdout.is_empty() {
                Value::Null
            } else {
                serde_json::from_slice(&out.stdout).unwrap()
            }
        }
    }

    #[test]
    fn online_is_explicit_and_reviewable() {
        let f = Fixture::new("ok");
        let fake = FakeCodex::new(&f);
        fs::remove_file(f.0.join("screen")).unwrap();
        let preview = fake.run(&f, &["--codex", "--dry-run"], "", 0);
        assert_eq!(preview["windows"], 1);
        for args in [
            vec!["--codex", "--overnight"],
            vec!["--codex", "--deterministic"],
            vec!["--codex", "--gpu-layers", "0"],
            vec!["--codex-model", "test"],
        ] {
            fake.run(&f, &args, "", 2);
        }
        assert!(!f.0.join("calls").exists());
        let report = fake.run(
            &f,
            &[
                "--codex",
                "--scene",
                SCENE,
                "--codex-model",
                "test",
                "--pass",
                "repeated-article",
            ],
            "",
            0,
        );
        assert_eq!(report["codex"]["model"], "test");
        assert!(report.get("screen").is_none());
        let hit = &report["scenes"][0]["findings"][0];
        assert_eq!(hit["check"], "repeated-article");
        assert_eq!(hit["start_byte"], SAMPLE.find("the").unwrap());
        assert_eq!(hit["quote"], "the the");
        let show = f.review(&["show", &f.id()], true);
        assert_eq!(show["open"], 1);
        assert_eq!(show["scenes"][0]["complete"], true);
        assert_eq!(
            fs::read_to_string(f.0.join("book").join(SCENE)).unwrap(),
            SAMPLE
        );
    }

    #[test]
    fn mechanical_punctuation_is_codex_only() {
        assert!(
            novel::proofread::catalogue::instruction("punctuation")
                .unwrap()
                .starts_with("Missing or misplaced commas")
        );
        let f = Fixture::new("ok");
        let fake = FakeCodex::new(&f);
        for args in [&["--codex"][..], &["--codex", "--pass", "punctuation"]] {
            let report = fake.run(&f, args, "punctuation", 0);
            let hit = &report["scenes"][0]["findings"][0];
            assert_eq!(hit["uncertain"], true);
            assert_eq!(hit["check"], "punctuation");
            assert!(
                hit["reason"]
                    .as_str()
                    .unwrap()
                    .starts_with("Mechanical punctuation")
            );
        }
    }

    #[test]
    fn online_failure_prints_runnable_resume_command() {
        let f = Fixture::new("ok");
        let fake = FakeCodex::new(&f);
        let path = "manuscript/part-one/chapter-one/reader's notes $HOME.txt";
        fs::write(f.0.join("book").join(path), SAMPLE).unwrap();
        let out = f
            .command(&[
                "--codex",
                "--scene",
                SCENE,
                "--scene",
                path,
                "--overnight",
                "--budget-seconds",
                "60",
                "--max-requests",
                "5",
                "--codex-model",
                "test",
                "--pass",
                "repeated-article",
            ])
            .env("PATH", &fake.0)
            .env("FAKE", "fail")
            .output()
            .unwrap();
        assert_eq!(out.status.code(), Some(1));
        let report: Value = serde_json::from_slice(&out.stdout).unwrap();
        let stderr = String::from_utf8(out.stderr).unwrap();
        let line = stderr.lines().last().unwrap();
        assert!(line.ends_with("--max-requests 5"));
        assert!(line.contains("--budget-seconds 60"));
        assert!(line.contains("--resume "));
        // Run only the synthetic, shell-quoted test command with the fake CLI on PATH.
        let resumed = Command::new("/bin/sh")
            .args(["-c", line])
            .env("PATH", &fake.0)
            .env("XDG_STATE_HOME", &f.0)
            .env("FAKE", "clean")
            .current_dir(&f.0)
            .output()
            .unwrap();
        assert!(resumed.status.success(), "{resumed:?}");
        let done: Value = serde_json::from_slice(&resumed.stdout).unwrap();
        assert_eq!(done["run_id"], report["run_id"]);
        assert_eq!(done["status"], "complete");
        assert_eq!(done["codex"]["attempts"], 3);
        assert!(!String::from_utf8_lossy(&resumed.stderr).contains("--resume "));
    }

    #[test]
    fn online_resume_and_failures() {
        let f = Fixture::new("ok");
        let fake = FakeCodex::new(&f);
        for mode in ["fail", "bad", "tool"] {
            let report = fake.run(&f, &["--codex"], mode, 1);
            assert_eq!(report["scenes"][0]["screened"], 0);
            assert_eq!(report["status"], "failed");
        }
        fs::write(f.0.join("book").join(SCENE), "é".repeat(4200)).unwrap();
        let args = ["--codex", "--overnight", "--max-requests", "1"];
        let report = fake.run(&f, &args, "clean", 3);
        assert_eq!(report["scenes"][0]["screened"], 1);
        let id = report["run_id"].as_str().unwrap();
        fake.run(&f, &["--resume", id], "", 2);
        fake.run(&f, &["--codex", "--resume", id], "", 2);
        let done = fake.run(
            &f,
            &[
                "--codex",
                "--overnight",
                "--max-requests",
                "1",
                "--resume",
                id,
            ],
            "clean",
            0,
        );
        assert_eq!(done["scenes"][0]["screened"], 2);
        assert_eq!(done["codex"]["attempts"], 2);
        assert_eq!(
            fs::read_to_string(f.0.join("calls"))
                .unwrap()
                .lines()
                .count(),
            5
        );
    }
    #[test]
    fn review_saved_run() {
        use std::os::fd::AsRawFd;
        let f = Fixture::new("ok");
        fs::write(f.0.join("book/manuscript/extra.txt"), SAMPLE).unwrap();
        let value = f.run(&["--chapter", "manuscript/part-one/chapter-one"], 0);
        let id = f.id();
        assert!(value["project_id"].is_string());
        assert!(value["started_at"].as_u64().unwrap() <= value["checkpoint_at"].as_u64().unwrap());
        let dir = f.0.join("rustaaja/proofreading").join(&id);
        let raw = fs::read(dir.join("report.json")).unwrap();
        fs::remove_file(f.0.join("screen")).unwrap();
        let list = f.review(&["list"], true);
        assert_eq!(list["runs"][0]["linked"], true);
        assert!(list["runs"][0].get("scenes").is_none());
        let show = f.review(&["show", &id], true);
        assert_eq!(show["files"], 1);
        assert_eq!(show["scenes"][0]["path"], SCENE);
        assert_eq!(show["open"], 1);
        assert_eq!(show["scenes"][0]["current"], true);
        assert_eq!(show["scenes"][0]["complete"], true);
        let token = show["token"].as_str().unwrap();
        f.review(&["resolve", &id, token, "0"], false);
        f.review(&["classify", &id, token, "0"], false);
        f.review(&["classify", &id, token, "0", "correct"], true);
        assert_eq!(raw, fs::read(dir.join("report.json")).unwrap());
        assert_eq!(
            fs::metadata(dir.join("review.json")).unwrap().mode() & 0o777,
            0o600
        );
        f.review(&["delete", &id, token], false);
        let resolved = f.review(&["show", &id], true);
        assert_eq!(resolved["open"], 0);
        assert_eq!(resolved["total"], 1);
        assert_eq!(resolved["scenes"][0]["findings"][0]["decision"], "correct");
        assert_eq!(resolved["scenes"][0]["findings"][0]["resolved"], true);
        assert_eq!(resolved["scenes"][0]["findings"][0]["addressed"], false);
        f.review(&["resolve", &id, token, "0"], false);
        f.review(
            &["resolve", &id, resolved["token"].as_str().unwrap(), "0"],
            true,
        );
        let done = f.review(&["show", &id], true);
        assert_eq!(done["scenes"][0]["findings"][0]["decision"], "correct");
        assert_eq!(done["scenes"][0]["findings"][0]["addressed"], true);
        assert_eq!(done["open"], 0);
        f.review(&["reopen", &id, done["token"].as_str().unwrap(), "0"], true);
        let pending = f.review(&["show", &id], true);
        assert_eq!(pending["scenes"][0]["findings"][0]["addressed"], false);
        assert_eq!(pending["scenes"][0]["findings"][0]["decision"], "correct");
        f.review(
            &["reopen", &id, pending["token"].as_str().unwrap(), "0"],
            true,
        );
        assert_eq!(f.review(&["show", &id], true)["open"], 1);
        assert_eq!(raw, fs::read(dir.join("report.json")).unwrap());
        fs::write(dir.join("extra.txt"), "extra").unwrap();
        f.review(&["delete", &id, token], false);
        std::os::unix::fs::symlink(f.0.join("book"), dir.join("link")).unwrap();
        let lock = fs::File::open(&dir).unwrap();
        // SAFETY: this live directory descriptor belongs to the test.
        assert_eq!(unsafe { libc::flock(lock.as_raw_fd(), libc::LOCK_EX) }, 0);
        let show = f.review(&["show", &id], true);
        assert_eq!(show["extra_files"], 2);
        assert_eq!(show["active"], true);
        let token = show["token"].as_str().unwrap();
        f.review(&["delete", &id, token], false);
        drop(lock);
        f.review(&["delete", &id, token], true);
        assert!(!dir.exists());
        assert_eq!(
            fs::read_to_string(f.0.join("book").join(SCENE)).unwrap(),
            SAMPLE
        );
    }

    #[test]
    fn review_selected_report() {
        let f = Fixture::new("ok");
        let mut report = f.run(&[], 0);
        let id = f.id();
        report["project_id"] = json!("original");
        let dir = f.0.join("other home").join(&id);
        fs::create_dir_all(&dir).unwrap();
        let file = dir.join("report.json");
        fs::write(&file, report.to_string()).unwrap();
        let path = file.to_str().unwrap();
        let show = f.review(&["--report", path, "show"], true);
        assert_eq!(show["linked"], false);
        assert_eq!(show["matching"], 1);
        assert_eq!(show["standalone"], false);
        let token = show["token"].as_str().unwrap();
        f.review(&["--report", path, "delete", &id, token], false);
        f.review(&["--report", path, "associate", &id, token], false);
        f.review(
            &[
                "--report",
                path,
                "classify",
                &id,
                token,
                "0",
                "false-positive",
            ],
            true,
        );
        let state: Value =
            serde_json::from_slice(&fs::read(dir.join("review.json")).unwrap()).unwrap();
        assert_eq!(state["project_id"], "original");
        assert_eq!(f.review(&["--report", path, "show"], true)["open"], 0);
        assert_eq!(f.review(&["show", &id], true)["open"], 1);
        let loose = f.0.join("report.json");
        fs::copy(&file, &loose).unwrap();
        let path = loose.to_str().unwrap();
        let show = f.review(&["--report", path, "show"], true);
        assert_eq!(show["standalone"], true);
        f.review(
            &[
                "--report",
                path,
                "classify",
                &id,
                show["token"].as_str().unwrap(),
                "0",
                "intentional",
            ],
            false,
        );
        assert!(!f.0.join("review.json").exists());
        let inside = f.0.join("book/report.json");
        fs::copy(file, &inside).unwrap();
        f.review(&["--report", inside.to_str().unwrap(), "show"], false);
    }

    #[test]
    fn review_legacy_and_foreign_runs() {
        let f = Fixture::new("ok");
        let mut value = f.run(&[], 0);
        let id = f.id();
        let dir = f.0.join("rustaaja/proofreading").join(&id);
        let file = dir.join("report.json");
        value["project_id"] = json!("another-book");
        fs::write(&file, value.to_string()).unwrap();
        assert_eq!(f.review(&["list"], true)["runs"], json!([]));
        assert_eq!(
            f.review(&["list", "--all"], true)["runs"][0]["linked"],
            false
        );
        f.review(&["show", &id], false);
        value.as_object_mut().unwrap().remove("project_id");
        value.as_object_mut().unwrap().remove("started_at");
        value["status"] = json!("running");
        let duplicate = value["scenes"][0]["findings"][0].clone();
        value["scenes"][0]["findings"]
            .as_array_mut()
            .unwrap()
            .push(duplicate);
        fs::write(&file, value.to_string()).unwrap();
        let list = f.review(&["list"], true);
        let run = &list["runs"][0];
        assert_eq!(run["matching"], 1);
        assert_eq!(run["status"], "interrupted");
        assert!(run["started_at"].is_number());
        f.review(&["associate", &id, run["token"].as_str().unwrap()], true);
        let show = f.review(&["show", &id], true);
        f.review(
            &[
                "classify",
                &id,
                show["token"].as_str().unwrap(),
                "1",
                "intentional",
            ],
            true,
        );
        let show = f.review(&["show", &id], true);
        assert_eq!(show["open"], 1);
        assert_eq!(show["scenes"][0]["findings"][0]["resolved"], false);
        assert_eq!(show["scenes"][0]["findings"][1]["resolved"], true);
        assert_eq!(show["scenes"][0]["findings"][1]["decision"], "intentional");
        f.review(
            &["resolve", &id, show["token"].as_str().unwrap(), "1"],
            false,
        );
        let sidecar = dir.join("review.json");
        let mut state: Value = serde_json::from_slice(&fs::read(&sidecar).unwrap()).unwrap();
        assert_eq!(state["version"], 2);
        state["version"] = json!(1);
        state["resolved"][0]
            .as_object_mut()
            .unwrap()
            .remove("decision");
        fs::write(&sidecar, state.to_string()).unwrap();
        let legacy = f.review(&["show", &id], true);
        let previous = &legacy["scenes"][0]["findings"][1];
        assert_eq!(previous["resolved"], true);
        assert!(previous["decision"].is_null());
        f.review(
            &[
                "classify",
                &id,
                legacy["token"].as_str().unwrap(),
                "1",
                "correct",
            ],
            true,
        );
        let changed = f.review(&["show", &id], true);
        assert_eq!(changed["open"], 1);
        assert_eq!(changed["total"], 2);
        assert_eq!(changed["scenes"][0]["findings"][1]["decision"], "correct");
        value["scenes"][0]["path"] = json!("manuscript/../book.toml");
        fs::write(&file, value.to_string()).unwrap();
        f.review(&["show", &id], false);
        fs::write(&file, "{").unwrap();
        assert!(f.review(&["list", "--all"], true)["runs"][0]["unreadable"].is_string());
        f.review(&["show", "../1-1"], false);
        fs::remove_file(&file).unwrap();
        std::os::unix::fs::symlink(f.0.join("book").join(SCENE), file).unwrap();
        f.review(&["show", &id], false);
    }

    #[test]
    fn unresolved_and_stale_never_pass() {
        for mode in ["invalid", "stale"] {
            let f = Fixture::new(mode);
            let v = f.run(&["--pass", "agreement"], 3);
            assert_eq!(v["status"], "partial");
            assert_eq!(v["scenes"][0]["findings"], json!([]));
            if mode == "invalid" {
                assert_eq!(v["scenes"][0]["unresolved"], json!([0]));
            } else {
                assert!(
                    v["scenes"][0]["error"]
                        .as_str()
                        .unwrap()
                        .contains("changed")
                );
            }
        }
    }

    #[test]
    fn limited_restart_resume_and_stale_rejection() {
        let f = Fixture::new("crash");
        let v = f.run(&["--pass", "repeated-article"], 3);
        assert_eq!(v["scenes"][0]["screened"], 1);
        assert_eq!(v["recoveries"].as_array().unwrap().len(), 1);
        let id = f.id();
        let args = ["--pass", "repeated-article", "--resume", &id];
        fs::write(f.0.join("ok"), "").unwrap();
        let v = f.run(&args, 0);
        assert_eq!(v["scenes"][0]["screened"], 1);
        assert_eq!(v["scenes"][0]["findings"][0]["quote"], "the the");
        fs::write(f.0.join("book").join(SCENE), "Ω").unwrap();
        f.run(&args, 2);
        f.run(&["--status", "../"], 2);
    }

    #[test]
    fn disabled_unregistered_missing_and_malformed() {
        let f = Fixture::new("clean");
        let book = f.0.join("book");
        let structure = book.join("structure.toml");
        fs::write(
            &structure,
            fs::read_to_string(&structure).unwrap().replace(
                "\"scene-one.txt\"",
                "{file=\"scene-one.txt\",enabled=false}, \"missing.txt\"",
            ),
        )
        .unwrap();
        fs::write(book.join("manuscript/draft.txt"), "[invalid]").unwrap();
        fs::write(book.join("manuscript/extra.txt"), "Ω").unwrap();
        std::os::unix::fs::symlink(book.join(SCENE), book.join("manuscript/link.txt")).unwrap();
        let v = f.run(&["--pass", "tense"], 3);
        let scenes = v["scenes"].as_array().unwrap();
        assert_eq!(scenes.len(), 4);
        assert_eq!(scenes[0]["path"], SCENE);
        assert!(scenes[1]["error"].is_string());
        assert_eq!(scenes[2]["registered"], false);
        assert!(scenes[2]["error"].is_string());
        assert_eq!(scenes[3]["screened"], 1);
        let active = f.run(&["--active-only"], 3);
        assert_eq!(active["scenes"].as_array().unwrap().len(), 1);
    }

    #[test]
    fn oversized_utf8_sentence_is_split() {
        let f = Fixture::new("split");
        fs::write(f.0.join("book").join(SCENE), "Ω".repeat(9000)).unwrap();
        let v = f.run(&["--pass", "missing-be"], 0);
        assert_eq!(v["scenes"][0]["screened"], 1);
    }

    #[test]
    fn interrupted_supervisor_releases_lock_and_preserves_screening() {
        use std::{
            process::Stdio,
            time::{Duration, Instant},
        };
        let f = Fixture::new("interrupt");
        let mut child = f
            .command(&["--pass", "repeated-article"])
            .stdout(Stdio::null())
            .stderr(Stdio::null())
            .spawn()
            .unwrap();
        let start = Instant::now();
        while !f.0.join("waiting").exists() {
            if start.elapsed() > Duration::from_secs(6) || child.try_wait().unwrap().is_some() {
                let _ = child.kill();
                let _ = child.wait();
                panic!("worker did not reach verification");
            }
            std::thread::sleep(Duration::from_millis(10));
        }
        let id = f.id();
        let args = ["--pass", "repeated-article", "--resume", &id];
        let status = f.run(&["--status", &id], 0);
        let busy = f.command(&args).output().unwrap();
        child.kill().unwrap();
        child.wait().unwrap();
        assert_eq!(status["status"], "running");
        assert_eq!(busy.status.code(), Some(2));
        assert_eq!(f.run(&["--status", &id], 0)["status"], "interrupted");
        fs::write(f.0.join("ok"), "").unwrap();
        assert_eq!(f.run(&args, 0)["scenes"][0]["verified"], json!([0]));
    }

    #[test]
    fn scope_and_runtime_cannot_escape_through_the_book() {
        let f = Fixture::new("clean");
        f.run(&["--scene", "../outside.txt"], 2);
        f.run(&["--pass", "unknown"], 2);
        f.run(&["--gpu-layers", "-1"], 2);
        let model = f.0.join("book/fake.gguf");
        fs::write(&model, "GGUF").unwrap();
        f.run(&["--model", model.to_str().unwrap()], 2);
        assert!(!f.0.join("rustaaja/proofreading").exists());
    }

    #[test]
    fn overnight_progress_describes_each_phase() {
        let f = Fixture::new("night-second");
        let out = f.command(&["--overnight"]).output().unwrap();
        let log = String::from_utf8(out.stderr).unwrap();
        assert!(out.status.success(), "{log}");
        assert!(log.contains(&format!(
            "Scan 0.0% (0/6)  |  repeats & conflicting verbs  |  chunk 1/1  |  {SCENE}"
        )));
        assert!(
            log.lines()
                .any(|line| line.starts_with("Scan 16.6% (1/6)  |  ETA ")
                    && line.contains("  |  missing words & fragments"))
        );
        assert_eq!(log.matches("  |  ETA ").count(), 5);
        assert!(!log.contains("Estimated scan time"));
        assert!(log.contains("Scan 100.0% (6/6)  |  complete"));
        assert!(log.contains("Optional reread  0 done"));
        assert!(log.contains("Verify 0/1 sentences done"));
        assert!(!log.contains("first-0"));
        assert_eq!(
            serde_json::from_slice::<Value>(&out.stdout).unwrap()["status"],
            "complete"
        );
    }

    #[test]
    fn overnight_second_reader_and_deduplication() {
        for mode in ["night-second", "night-restart"] {
            let f = Fixture::new(mode);
            let v = f.run(&["--overnight"], 0);
            let s = &v["scenes"][0];
            assert_eq!(v["status"], "complete");
            assert_eq!(v["overnight"]["screened"], 6);
            assert_eq!(v["overnight"]["budget_seconds"], 43200);
            assert_eq!(v["overnight"]["repeated"], 6);
            assert_eq!(v["overnight"]["reviewed"], 1);
            assert_eq!(s["findings"].as_array().unwrap().len(), 1);
            assert_eq!(s["findings"][0]["uncertain"], false);
            assert_eq!(s["findings"][0]["check"], "repeated-article");
            assert_eq!(
                v["overnight"]["second_reader_findings"],
                usize::from(mode == "night-second")
            );
            assert_eq!(
                v["overnight"]["failures"],
                usize::from(mode == "night-restart")
            );
            assert_eq!(s["overnight"]["by_check"]["agreement"], 1);
            let review = f.review(&["show", &f.id()], true);
            assert_eq!(review["overnight"], true);
            assert_eq!(review["open"], 1);
            assert_eq!(review["pending"], 0);
            assert_eq!(review["scenes"][0]["complete"], true);
            assert_eq!(review["screened"], review["planned"]);
            let resumed = f.run(&["--overnight", "--resume", &f.id()], 0);
            assert_eq!(resumed["scenes"], v["scenes"]);
        }
    }

    #[test]
    fn learned_spellings_are_hints_not_exclusions() {
        for mode in ["hints", "night-hints"] {
            let f = Fixture::new(mode);
            let directory = f.0.join("book/.rustaaja-gui");
            fs::create_dir_all(&directory).unwrap();
            let file = directory.join("dictionary.txt");
            let entries = "É\r\nTHE\nUnusedEntry\n";
            fs::write(&file, entries).unwrap();
            let mut args = vec![];
            if mode.starts_with("night") {
                args.push("--overnight");
            }
            let v = f.run(&args, 0);
            assert_eq!(v["scenes"][0]["findings"][0]["quote"], "the the");
            assert!(!v.to_string().contains("UnusedEntry"));
            assert_eq!(fs::read_to_string(&file).unwrap(), entries);
            fs::write(file, "UnusedEntry\n").unwrap();
            let id = f.id();
            args.extend(["--resume", &id]);
            f.run(&args, 2);
            assert_eq!(f.run(&["--status", &id], 0), v);
        }
    }

    #[test]
    fn vocabulary_never_displaces_context() {
        let f = Fixture::new("night-full-context");
        let directory = f.0.join("book/.rustaaja-gui");
        fs::create_dir_all(&directory).unwrap();
        fs::write(directory.join("dictionary.txt"), "the\n").unwrap();
        let value = f.run(&["--overnight"], 0);
        assert!(f.0.join("hints-overflow").exists());
        assert_eq!(value["scenes"][0]["findings"][0]["quote"], "the the");
    }

    #[test]
    fn overnight_deadline_and_controls() {
        let f = Fixture::new("night-stall");
        let start = std::time::Instant::now();
        let v = f.run(&["--overnight", "--budget-seconds", "1"], 3);
        assert_eq!(v["overnight"]["budget_seconds"], 1);
        assert!(start.elapsed().as_secs() < 5);
        assert_eq!(v["status"], "partial");
        assert_eq!(v["overnight"]["screened"], 0);
        let f = Fixture::new("night-blind");
        let v = f.run(&["--overnight", "--pass", "agreement", "--cpu-fallback"], 1);
        assert_eq!(v["status"], "failed");
        assert_eq!(v["overnight"]["failures"], 3);
        assert_eq!(v["overnight"]["screened"], 0);
        f.run(&["--deterministic", "--overnight"], 2);
        f.run(&["--budget-seconds", "1"], 2);
    }

    #[test]
    fn overnight_changed_scene_and_low_yield() {
        let f = Fixture::new("night-changed");
        let v = f.run(&["--overnight"], 0);
        assert_eq!(v["scenes"][0]["overnight"]["changes"], 1);
        assert_eq!(v["scenes"][0]["findings"], json!([]));
        let f = Fixture::new("night-clean");
        for name in ["a", "b"] {
            fs::write(f.0.join(format!("book/manuscript/{name}.txt")), SAMPLE).unwrap();
        }
        let v = f.run(&["--overnight"], 0);
        assert_eq!(v["overnight"]["screened"], 18);
        assert_eq!(v["overnight"]["repeated"], 12);
        for (i, scene) in v["scenes"].as_array().unwrap().iter().enumerate() {
            assert_eq!(
                scene["overnight"]["second"],
                json!([i, i + 1, i + 2, i + 3])
            );
        }
    }

    #[test]
    fn overnight_graceful_stop_and_resume() {
        use std::{
            process::Stdio,
            time::{Duration, Instant},
        };
        let f = Fixture::new("night-cancel");
        let mut child = f
            .command(&["--overnight"])
            .stdout(Stdio::piped())
            .stderr(Stdio::null())
            .spawn()
            .unwrap();
        let start = Instant::now();
        while !f.0.join("waiting").exists() {
            if start.elapsed() > Duration::from_secs(5) || child.try_wait().unwrap().is_some() {
                let _ = child.kill();
                let _ = child.wait();
                panic!("worker did not reach overnight verification")
            }
            std::thread::sleep(Duration::from_millis(10));
        }
        // SAFETY: this PID belongs to the child held by this test.
        unsafe {
            libc::kill(child.id() as i32, libc::SIGTERM);
        }
        let out = child.wait_with_output().unwrap();
        assert_eq!(out.status.code(), Some(130));
        let v: Value = serde_json::from_slice(&out.stdout).unwrap();
        assert_eq!(v["status"], "interrupted");
        assert_eq!(v["overnight"]["pending"], 1);
        fs::write(f.0.join("ok"), "").unwrap();
        let resumed = f.run(&["--overnight", "--resume", &f.id()], 0);
        assert_eq!(resumed["overnight"]["screened"], 6);
        assert_eq!(resumed["overnight"]["reviewed"], 1);
    }

    #[test]
    fn overnight_partial_evidence_is_preserved() {
        let f = Fixture::new("night-mixed");
        let v = f.run(&["--overnight", "--pass", "repeated-article"], 3);
        assert_eq!(v["status"], "partial");
        assert_eq!(v["overnight"]["pending"], 1);
        assert_eq!(v["overnight"]["failures"], 0);
        let hits = v["scenes"][0]["findings"].as_array().unwrap();
        assert_eq!(hits.len(), 1);
        assert_eq!(hits[0]["uncertain"], true);
        assert_eq!(hits[0]["quote"], "the the");
        assert!(!v.to_string().contains("absent"));
    }

    #[test]
    fn overnight_falls_back_to_cpu_only_when_permitted() {
        let f = Fixture::new("night-oom");
        let v = f.run(
            &[
                "--overnight",
                "--pass",
                "repeated-article",
                "--cpu-fallback",
            ],
            0,
        );
        assert_eq!(v["overnight"]["failures"], 2);
        assert_eq!(v["overnight"]["last_worker"], "batch 32, GPU layers 0");
        assert_eq!(v["scenes"][0]["retries"], 2);
        let f = Fixture::new("night-oom");
        let v = f.run(&["--overnight", "--pass", "repeated-article"], 1);
        assert_eq!(v["overnight"]["failures"], 3);
        assert_eq!(v["overnight"]["last_worker"], "batch 32, GPU layers 8");
    }

    #[test]
    fn overnight_failed_checkpoint_preserves_previous_report() {
        use std::os::unix::process::CommandExt;
        let f = Fixture::new("night-clean");
        let original = f.run(&["--overnight", "--pass", "agreement"], 0);
        let id = f.id();
        let mut command = f.command(&["--overnight", "--pass", "agreement", "--resume", &id]);
        // SAFETY: apply a one-byte file limit to this child alone. The failed
        // checkpoint write must not replace the previously published report.
        unsafe {
            command.pre_exec(|| {
                libc::signal(libc::SIGXFSZ, libc::SIG_IGN);
                let limit = libc::rlimit {
                    rlim_cur: 1,
                    rlim_max: 1,
                };
                if libc::setrlimit(libc::RLIMIT_FSIZE, &limit) != 0 {
                    return Err(std::io::Error::last_os_error());
                }
                Ok(())
            });
        }
        assert!(!command.output().unwrap().status.success());
        assert_eq!(f.run(&["--status", &id], 0), original);
    }
}
