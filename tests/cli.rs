use serde_json::Value;
use std::process::{Command, Output};

fn novel(args: &[&str]) -> Output {
    Command::new(env!("CARGO_BIN_EXE_novel"))
        .args(args)
        .output()
        .unwrap()
}

fn records(args: &[&str], status: i32) -> Vec<Value> {
    let output = novel(args);
    assert_eq!(output.status.code(), Some(status), "{args:?}: {output:?}");
    assert!(output.stderr.is_empty());
    assert!(output.stdout.ends_with(b"\n"));
    let records: Vec<Value> = std::str::from_utf8(&output.stdout)
        .unwrap()
        .lines()
        .map(|line| serde_json::from_str(line).unwrap())
        .collect();
    assert_eq!(records.len(), 3);
    for (i, r) in records.iter().enumerate() {
        assert_eq!(r["v"], 1);
        assert_eq!(r["seq"], i + 1);
        assert!(r.get("command").is_some());
        assert_eq!(r["command"], records[0]["command"]);
    }
    assert_eq!(records[0]["event"], "operation_started");
    assert_eq!(records[1]["event"], "diagnostic");
    assert_eq!(records[1]["severity"], "error");
    assert!(records[1]["file"].is_null() && records[1]["span"].is_null());
    assert_eq!(records[2]["event"], "operation_finished");
    assert_eq!(records[2]["success"], false);
    assert_eq!(records[2]["exit_code"], status);
    assert_eq!(records[2]["errors"], 1);
    assert_eq!(records[2]["warnings"], 0);
    assert_eq!(records[2]["infos"], 0);
    records
}

#[test]
fn commands_do_not_claim_success_or_modify_sources() {
    for args in [
        "stats --by-scene",
        "stats --by-chapter",
        "clean",
        "build all --strict",
        "build epub --chapters 1,3,7-10",
        "build odt --chapter a --chapter b",
        "build pdf --part a --part b",
        "build pdf --scene a --scene b --export-profile paperback",
    ] {
        let mut argv = vec!["--project", "examples/example-novel", "--format", "ndjson"];
        argv.extend(args.split_whitespace());
        let r = records(&argv, 4);
        assert_eq!(r[0]["command"], argv[4]);
        assert_eq!(r[1]["code"], "E0902");
        assert!(
            r[1]["message"]
                .as_str()
                .unwrap()
                .contains("not implemented")
        );
        if argv[4] == "build" {
            assert_eq!(r[0]["target"], argv[5]);
        }
    }
}

#[test]
fn missing_and_unknown_commands_have_explicit_null_commands() {
    for args in [
        &["--format", "ndjson"][..],
        &["--format", "ndjson", "nonsense"],
        &["nonsense", "build", "pdf", "--format=ndjson"],
        &["--project", "stats", "--format=ndjson"],
    ] {
        let r = records(args, 2);
        assert!(r[0]["command"].is_null());
        assert!(r[0]["target"].is_null());
        assert_eq!(r[1]["code"], "E0401");
    }
}

#[test]
fn unavailable_command_in_human_mode() {
    let output = novel(&["stats"]);
    assert_eq!(output.status.code(), Some(4));
    assert!(output.stdout.is_empty());
    assert!(output.stderr.starts_with(b"E0902:"));
}

#[test]
fn rejects_bad_arguments() {
    for args in [
        "init",
        "validate --export-profile epub --all-export-profiles",
        "stats --by-scene --by-chapter",
        "build all --export-profile x",
        "build",
        "build html",
        "build pdf --part a --scene b",
        "build epub --chapters 1 --chapter a",
        "clean --force",
        "tree --unknown",
    ] {
        let mut argv: Vec<_> = args.split_whitespace().collect();
        argv.push("--format=ndjson");
        let r = records(&argv, 2);
        assert_eq!(r[1]["code"], "E0401");
        assert_eq!(r[0]["command"], argv[0]);
    }
    for list in [
        "0", "-1", "1,", "1-0", "3-2", "1--3", "a", "1, 2", "1\n2", "+3", "",
    ] {
        records(
            &["build", "pdf", "--format", "ndjson", "--chapters", list],
            2,
        );
    }
}

#[test]
fn human_and_help_streams() {
    for args in [&["stats"][..], &["build", "bad"], &["--invalid"]] {
        let o = novel(args);
        assert!(!o.status.success() && o.stdout.is_empty() && !o.stderr.is_empty());
        assert!(!o.stderr.contains(&27));
    }
    for flag in ["--help", "--version"] {
        let o = novel(&["--format", "ndjson", flag]);
        assert!(o.status.success() && o.stderr.is_empty());
        assert!(String::from_utf8(o.stdout).unwrap().contains("novel"));
    }
}
