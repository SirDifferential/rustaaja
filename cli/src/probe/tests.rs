use super::*;
use crate::{Anchor, Case, anchors, evaluate, request};
use serde_json::json;
use std::io::{BufRead, BufReader};
use std::os::unix::net::UnixListener;

// Re-execute just this test as an isolated stand-in. No model or llama.cpp installation.
#[test]
#[ignore = "child process entry point"]
fn fake_worker() {
    let Ok(mode) = std::env::var("RUSTAAJA_PROBE_FIXTURE") else {
        return;
    };
    if mode == "crash" {
        std::process::exit(7);
    }
    let listener = UnixListener::bind("worker.sock").unwrap();
    let mut scans = 0;
    for stream in listener.incoming() {
        let mut stream = stream.unwrap();
        let mut reader = BufReader::new(&stream);
        let mut line = String::new();
        reader.read_line(&mut line).unwrap();
        let health = line.starts_with("GET /health ");
        assert!(health || line.starts_with("POST /v1/chat/completions "));
        let mut length = 0;
        loop {
            line.clear();
            reader.read_line(&mut line).unwrap();
            if line == "\r\n" {
                break;
            }
            if let Some(size) = line.to_lowercase().strip_prefix("content-length: ") {
                length = size.trim().parse().unwrap();
            }
        }
        let body = if health {
            json!({"status":"ok"}).to_string()
        } else {
            let mut payload = vec![0; length];
            reader.read_exact(&mut payload).unwrap();
            let input: Value = serde_json::from_slice(&payload).unwrap();
            assert_eq!(input["messages"].as_array().unwrap().len(), 2);
            assert_eq!(input["cache_prompt"], false);
            assert_eq!(input["max_tokens"], 384);
            assert_eq!(input["response_format"]["type"], "json_schema");
            assert_eq!(input["seed"], 42 + scans);
            scans += 1;
            match mode.as_str() {
                "hang" => { thread::sleep(Duration::from_secs(30)); return; }
                "malformed" => "{".to_owned(),
                "oversize" => "x".repeat(70000),
                _ => json!({
                    "choices":[{"finish_reason":if mode=="cut" {"length"} else {"stop"},
                       "message":{"content":"{\"findings\":[]}"}}],
                    "usage":{"prompt_tokens":if mode=="overflow" {2048} else {40}, "completion_tokens":6}
                }).to_string(),
            }
        };
        write!(stream,"HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{}",body.len(),body).unwrap();
    }
}

fn fake(mode: &str) -> Result<Server> {
    let mut command = Command::new(std::env::current_exe().unwrap());
    command
        .args(["--ignored", "--exact", "server::tests::fake_worker"])
        .env("RUSTAAJA_PROBE_FIXTURE", mode);
    Server::spawn(command, Socket::new()?, Duration::from_secs(3))
}

fn case() -> Case {
    Case {
        pass: "repeated-article".into(),
        text: "word".into(),
        expected: vec![],
    }
}

#[test]
fn two_fresh_requests_and_cleanup() {
    let mut worker = fake("ok").unwrap();
    let socket = worker.socket.0.clone();
    evaluate(&mut worker, &[case()], 2).unwrap();
    drop(worker);
    assert!(!socket.parent().unwrap().exists());
}

#[test]
fn failures_are_incomplete() {
    assert!(fake("crash").is_err());
    for mode in ["malformed", "oversize", "cut", "overflow", "hang"] {
        let mut worker = fake(mode).unwrap();
        let started = Instant::now();
        assert!(evaluate(&mut worker, &[case()], 1).is_err(), "{mode}");
        drop(worker);
        assert!(started.elapsed() < Duration::from_secs(5));
    }
}

#[test]
fn evidence_and_labels() {
    let anchor = |occurrence| Anchor {
        quote: "é".to_owned(),
        occurrence,
    };
    let text = "é é";
    assert_eq!(
        anchors(text, vec![anchor(1), anchor(2), anchor(1)])
            .unwrap()
            .len(),
        2
    );
    assert!(anchors(text, vec![anchor(3)]).is_err());
    let mut data = case();
    let prompt = request(&data, false).unwrap();
    data.expected.push(anchor(1));
    assert_eq!(prompt, request(&data, false).unwrap());
    data.pass = "unknown".into();
    assert!(request(&data, false).is_err());
}

#[test]
fn rejects_missing_components() {
    let mock = std::env::current_exe().unwrap();
    let socket = Socket::new().unwrap();
    let mut args = Worker {
        server: socket.0.clone(),
        model: socket.0.clone(),
        batch: 128,
        gpu_layers: "0".into(),
    };
    assert!(
        command(&args, &socket.0)
            .unwrap_err()
            .contains("llama-server")
    );
    args.server = mock;
    assert!(command(&args, &socket.0).unwrap_err().contains("GGUF"));
}

#[test]
fn rejects_absent_anchors_and_limits_response_size() {
    let anchor = || Anchor {
        quote: "absent".into(),
        occurrence: 1,
    };
    assert!(anchors("word", vec![anchor()]).is_err());
    assert!(anchors("absent", vec![anchor(); 9]).is_err());
    assert_eq!(crate::ratio(0, 0), None);
    assert_eq!(crate::ratio(1, 2), Some(0.5));
}

#[test]
fn mixed_evidence_and_repeated_sweeps() {
    use crate::{Answer, Coverage, Score};
    let mark = |word: &str, occurrence| Anchor {
        quote: word.into(),
        occurrence,
    };
    let mut data = case();
    data.text = "α β β γ".into();
    data.expected = vec![mark("α", 1), mark("γ", 1)];
    let mut seen = Coverage::default();
    let mut first = Score::default();
    first
        .record(
            &data,
            Answer {
                findings: vec![mark("α", 9), mark("α", 1), mark("β", 2), mark("absent", 1)],
            },
            &mut seen,
        )
        .unwrap();
    assert_eq!(
        (
            first.hits,
            first.missed,
            first.extra,
            first.duplicates,
            first.rejected
        ),
        (1, 1, 0, 1, 2)
    );
    let mut combined = Score::default();
    combined
        .record(
            &data,
            Answer {
                findings: vec![mark("α", 1), mark("γ", 2)],
            },
            &mut seen,
        )
        .unwrap();
    assert_eq!(
        (
            combined.hits,
            combined.missed,
            combined.extra,
            combined.duplicates
        ),
        (2, 0, 0, 2)
    );
    assert!(
        combined
            .record(
                &data,
                Answer {
                    findings: vec![mark("α", 1); 8]
                },
                &mut seen
            )
            .is_err()
    );
}
