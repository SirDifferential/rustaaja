use super::{PREFIX, TARGET};
use novel::project::init;
use serde_json::Value;
use std::{
    fs,
    io::Write,
    path::{Path, PathBuf},
    process::{Command, Stdio},
    sync::atomic::{AtomicUsize, Ordering},
};

pub struct Temp(pub PathBuf);
impl Temp {
    fn new() -> Self {
        static NEXT: AtomicUsize = AtomicUsize::new(0);
        let path = Path::new(env!("CARGO_MANIFEST_DIR"))
            .join("../target")
            .join(format!(
                "{TARGET}-case-{}-{}",
                std::process::id(),
                NEXT.fetch_add(1, Ordering::Relaxed)
            ));
        fs::create_dir(&path).unwrap();
        Self(path)
    }
    pub fn starter(text: &str) -> Self {
        let t = Self::new();
        init(&t.0).unwrap();
        t.write("manuscript/part-one/chapter-one/scene-one.txt", text);
        t
    }
    pub fn write(&self, path: &str, data: &str) {
        fs::write(self.0.join(path), data).unwrap()
    }
    pub fn example() -> Self {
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
        copy(Path::new("../examples/example-novel"), &t.0);
        t
    }
    pub fn run(&self, args: &[&str], status: i32) -> Vec<Value> {
        // Concurrent JVM startups can exhaust the container's process limit.
        // Serialize only the EPUB CLI tests, keeping production tools unchanged.
        static JVM: std::sync::Mutex<()> = std::sync::Mutex::new(());
        let _slot = (TARGET == "epub").then(|| JVM.lock().unwrap_or_else(|e| e.into_inner()));
        let out = Command::new(env!("CARGO_BIN_EXE_rustaaja-cli"))
            .current_dir(&self.0)
            .env(
                "PATH",
                format!("{}:{}", self.0.display(), std::env::var("PATH").unwrap()),
            )
            .args(["--format", "ndjson", "build", TARGET])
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
    pub fn build(&self, args: &[&str]) -> PathBuf {
        let events = self.run(args, 0);
        let artifact = &events[events.len() - 2];
        assert_eq!(artifact["event"], "artifact");
        assert_eq!(artifact["target"], TARGET);
        assert!(
            events
                .iter()
                .any(|e| e["phase"] == format!("export_{TARGET}") && e["success"] == true)
        );
        assert_eq!(events[events.len() - 3]["phase"], "publish");
        self.0.join(artifact["path"].as_str().unwrap())
    }
}
impl Drop for Temp {
    fn drop(&mut self) {
        fs::remove_dir_all(&self.0).unwrap()
    }
}

pub fn read(file: &Path, member: &str) -> String {
    let out = Command::new("unzip")
        .arg("-p")
        .arg(file)
        .arg(format!("{PREFIX}{member}"))
        .output()
        .unwrap();
    assert!(out.status.success());
    String::from_utf8(out.stdout).unwrap()
}
pub fn xpath(xml: &str, expr: &str) -> String {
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
