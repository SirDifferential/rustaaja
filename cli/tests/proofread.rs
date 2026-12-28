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
                json!({"tokens":[1,2]})
            } else {
                assert!(route.starts_with("POST /v1/chat/completions "));
                let req: Value = serde_json::from_slice(&data).unwrap();
                assert_eq!(req["cache_prompt"], false);
                assert_eq!(req["messages"].as_array().unwrap().len(), 2);
                let user = req["messages"][1]["content"].as_str().unwrap();
                assert!(!user.contains("[emphasis]"));
                let response = if model.ends_with("screen") {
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
}
