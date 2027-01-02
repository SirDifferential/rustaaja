use super::{
    Project, Result,
    overnight::{Night, Progress},
    server::Worker,
    source::{Document, Input},
    vocabulary::Vocabulary,
};
use serde::{Deserialize, Serialize};
use std::os::fd::AsRawFd;
use std::{
    collections::{BTreeMap, BTreeSet},
    fs,
    os::unix::fs::{DirBuilderExt, OpenOptionsExt},
    path::PathBuf,
    time::{Instant, SystemTime},
};

#[derive(Serialize, Deserialize, Default)]
pub struct Scene {
    pub path: String,
    pub registered: bool,
    pub revision: String,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub overnight: Option<Progress>,
    pub windows: usize,
    pub screened: usize,
    pub groups_done: usize,
    pub targets: BTreeMap<usize, BTreeSet<usize>>,
    pub candidates: BTreeMap<usize, BTreeSet<usize>>,
    pub verified: BTreeSet<usize>,
    pub unresolved: BTreeSet<usize>,
    pub retries: usize,
    pub findings: Vec<Finding>,
    pub error: Option<String>,
}

#[derive(Serialize, Deserialize)]
pub struct Finding {
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub check: Option<String>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub reason: Option<String>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub uncertain: Option<bool>,
    pub line: usize,
    pub column: usize,
    pub start_byte: usize,
    pub end_byte: usize,
    pub quote: String,
    pub paragraph: usize,
}

impl Scene {
    pub fn new(input: Input, project: &Project) -> Self {
        let mut scene = Self {
            path: input.path,
            registered: input.registered,
            ..Default::default()
        };
        match Document::read(project, &scene.path) {
            Ok(doc) => scene.revision = doc.revision,
            Err(error) => scene.error = Some(error),
        }
        scene
    }
    pub fn read(&self, project: &Project) -> Result<Document> {
        let doc = Document::read(project, &self.path)?;
        if self.revision != doc.revision {
            return Err("Source changed during run".into());
        }
        Ok(doc)
    }
    pub fn invalidate(&mut self, error: String) {
        self.error = Some(error);
        self.findings.clear();
    }
    pub fn record(&mut self, doc: &Document, paragraph: usize, range: std::ops::Range<usize>) {
        let (line, column, start_byte, end_byte) =
            doc.paragraphs[paragraph].location(doc, range.clone());
        let quote = doc.paragraphs[paragraph].text[range].to_owned();
        self.findings.push(Finding {
            check: None,
            reason: None,
            uncertain: None,
            line,
            column,
            start_byte,
            end_byte,
            quote,
            paragraph,
        });
    }
}

#[derive(Serialize)]
pub struct Report<'a> {
    version: u8,
    pub run_id: String,
    project_id: String,
    started_at: u64,
    checkpoint_at: u64,
    fingerprint: String,
    pub recoveries: Vec<String>,
    pub peak_worker_kib: Option<u64>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub overnight: Option<Night>,
    #[serde(skip)]
    _lock: fs::File,
    #[serde(skip)]
    prior_seconds: u64,
    pub status: &'static str,
    pub scenes: Vec<Scene>,
    #[serde(skip)]
    pub vocabulary: Vocabulary,
    pub groups: Vec<Vec<&'a str>>,
    pub error: Option<String>,
    #[serde(skip_serializing_if = "Option::is_none")]
    screen: Option<&'a Worker>,
    #[serde(skip_serializing_if = "Option::is_none")]
    verify: Option<&'a Worker>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub codex: Option<super::codex::Settings>,
    elapsed_seconds: u64,
    #[serde(skip)]
    pub file: PathBuf,
    #[serde(skip)]
    start: Instant,
}

impl<'a> Report<'a> {
    pub fn new(
        scenes: Vec<Scene>,
        groups: Vec<Vec<&'a str>>,
        workers: Option<(&'a Worker, &'a Worker)>,
        codex: Option<super::codex::Settings>,
        project: &Project,
        resume: Option<&str>,
        night: Option<Night>,
    ) -> Result<Self> {
        let vocabulary = Vocabulary::load(project);
        let fingerprint = if let Some(settings) = &codex {
            let book = project
                .root
                .anchor()
                .canonicalize()
                .map_err(|e| e.to_string())?;
            let markup = project.root.text("markup.toml").map_err(|e| e.message)?;
            crate::stage::digest(&(
                super::codex::prompt_version(&groups),
                settings,
                book,
                markup,
                &vocabulary,
                &scenes,
                &groups,
            ))
            .map_err(|e| e.message)?
        } else {
            let (screen, verify) = workers.ok_or("Missing local workers")?;
            fingerprint(project, &scenes, &groups, screen, verify, &vocabulary)?
        };
        let dir = if let Some(id) = resume {
            directory(id)?
        } else {
            let id = SystemTime::now()
                .duration_since(SystemTime::UNIX_EPOCH)
                .unwrap_or_default()
                .as_nanos();
            let dir = root()?.join(format!("{id}-{}", std::process::id()));
            fs::DirBuilder::new()
                .recursive(true)
                .mode(0o700)
                .create(root()?)
                .and_then(|_| fs::DirBuilder::new().mode(0o700).create(&dir))
                .map_err(|e| format!("Cannot create private report directory: {e}"))?;
            dir
        };
        let lock = fs::File::open(&dir).map_err(|e| e.to_string())?;
        // SAFETY: lock is an open directory descriptor retained for the run.
        if unsafe { libc::flock(lock.as_raw_fd(), libc::LOCK_EX | libc::LOCK_NB) } != 0 {
            return Err("Run is already active or cannot be locked".into());
        }
        let run_id = dir.file_name().unwrap().to_string_lossy().into_owned();
        let mut report = Self {
            version: 1,
            started_at: start_time(&run_id).ok_or("Invalid run ID")?,
            checkpoint_at: 0,
            project_id: super::review::project_id(&project.root)?,
            run_id,
            fingerprint,
            vocabulary,
            _lock: lock,
            prior_seconds: 0,
            recoveries: vec![],
            peak_worker_kib: None,
            overnight: night,
            status: "running",
            scenes,
            groups,
            error: None,
            screen: workers.map(|w| w.0),
            verify: workers.map(|w| w.1),
            codex,
            elapsed_seconds: 0,
            file: dir.join("report.json"),
            start: Instant::now(),
        };
        if resume.is_some() {
            let previous: Checkpoint =
                serde_json::from_slice(&fs::read(&report.file).map_err(|e| e.to_string())?)
                    .map_err(|_| "Invalid checkpoint")?;
            if previous.version != 1
                || previous.fingerprint != report.fingerprint
                || report.scenes.len() != previous.scenes.len()
            {
                return Err("Run settings, selection or source revisions changed".into());
            }
            match (&mut report.codex, previous.codex) {
                (Some(current), Some(old)) => current.attempts = old.attempts,
                (None, None) => {}
                _ => return Err("Cannot change provider on resume".into()),
            }
            if let Some(night) = &mut report.overnight {
                let old = previous.overnight.ok_or("Not an overnight checkpoint")?;
                night.restore(old);
            } else if previous.overnight.is_some() {
                return Err("Use --overnight when resuming this run".into());
            }
            for (scene, mut prior) in report.scenes.iter_mut().zip(previous.scenes) {
                if report.overnight.is_some() {
                    super::overnight::restore(scene, prior, project, report.groups.len())?;
                    continue;
                }
                if prior.path != scene.path
                    || prior.revision != scene.revision
                    || prior.error.is_some()
                    || prior.groups_done > report.groups.len()
                    || !prior
                        .verified
                        .iter()
                        .all(|i| prior.candidates.contains_key(i))
                {
                    return Err("Cannot reuse a stale or invalid scene checkpoint".into());
                }
                let doc = scene.read(project)?;
                let windows = if report.codex.is_some() {
                    super::codex::windows(&doc).len()
                } else {
                    doc.windows().len()
                };
                if prior.targets.keys().ne(prior.candidates.keys())
                    || prior.targets.iter().any(|(&i, ids)| {
                        i >= doc.paragraphs.len()
                            || ids.is_empty()
                            || *ids.last().unwrap() >= doc.paragraphs[i].sentences().count()
                    })
                    || prior.screened > report.groups.len() * windows
                    || prior.screened < prior.groups_done * windows
                    || prior.screened > (prior.groups_done + 1) * windows
                {
                    return Err("Invalid checkpoint coverage".into());
                }
                prior.unresolved.clear();
                *scene = prior;
            }
            report.prior_seconds = previous.elapsed_seconds;
            report.recoveries = previous.recoveries;
            report.peak_worker_kib = previous.peak_worker_kib;
        }
        Ok(report)
    }
    pub fn save(&mut self) -> Result<()> {
        self.checkpoint_at = SystemTime::now()
            .duration_since(SystemTime::UNIX_EPOCH)
            .map_err(|e| e.to_string())?
            .as_secs();
        if self.overnight.is_some() {
            super::overnight::summarize(self);
        }
        self.elapsed_seconds = self
            .prior_seconds
            .saturating_add(self.start.elapsed().as_secs());
        let tmp = self
            .file
            .with_extension(format!("{}.tmp", std::process::id()));
        if tmp.exists() {
            fs::remove_file(&tmp).map_err(|e| e.to_string())?;
        }
        let mut f = fs::OpenOptions::new()
            .create_new(true)
            .write(true)
            .mode(0o600)
            .open(&tmp)
            .map_err(|e| e.to_string())?;
        serde_json::to_writer(&mut f, self).map_err(|e| e.to_string())?;
        f.sync_all()
            .and_then(|_| fs::rename(tmp, &self.file))
            .and_then(|_| self._lock.sync_all())
            .map_err(|e| e.to_string())
    }
    pub fn print(&self, json: bool) {
        if json {
            println!("{}", serde_json::to_string(self).unwrap());
            return;
        }
        if let Some(error) = &self.error {
            eprintln!("proofread: {error}");
        }
        if let Some(night) = &self.overnight {
            night.print(&self.scenes, &self.recoveries, self.groups.len());
            println!(
                "{} in {}s  {}",
                self.status,
                self.elapsed_seconds,
                self.file.display()
            );
            return;
        }
        for s in &self.scenes {
            if let Some(error) = &s.error {
                eprintln!("{}: {error}", s.path);
            }
            for id in &s.unresolved {
                eprintln!(
                    "{}: paragraph {} could not be verified within context or lacked unique evidence",
                    s.path,
                    id + 1
                );
            }
            for f in &s.findings {
                println!(
                    "{}:{}:{}: {} {:?}",
                    s.path,
                    f.line,
                    f.column,
                    f.check.as_deref().unwrap_or("review"),
                    f.quote
                );
            }
            println!(
                "{}  {}/{} groups, {}/{} flagged paragraphs verified, {} for review",
                s.path,
                s.groups_done,
                self.groups.len(),
                s.verified.len(),
                s.candidates.len(),
                s.findings.len()
            );
        }
        println!(
            "{} in {}s  {}",
            self.status,
            self.elapsed_seconds,
            self.file.display()
        );
    }
}

#[derive(Deserialize)]
struct Checkpoint {
    codex: Option<super::codex::Settings>,
    version: u8,
    fingerprint: String,
    scenes: Vec<Scene>,
    elapsed_seconds: u64,
    recoveries: Vec<String>,
    peak_worker_kib: Option<u64>,
    overnight: Option<Night>,
}

// Compare the caller's trusted configuration to saved state. Never execute a
// runtime or select a manuscript path supplied by a report.
fn fingerprint(
    project: &Project,
    scenes: &[Scene],
    groups: &[Vec<&str>],
    screen: &Worker,
    verify: &Worker,
    vocabulary: &Vocabulary,
) -> Result<String> {
    use std::os::unix::fs::MetadataExt;
    let mut stamps = vec![];
    for path in [&screen.server, &screen.model, &verify.model] {
        let m = fs::metadata(path).map_err(|e| e.to_string())?;
        stamps.push((m.dev(), m.ino(), m.len(), m.mtime(), m.mtime_nsec()));
    }
    let book = project
        .root
        .anchor()
        .canonicalize()
        .map_err(|e| e.to_string())?;
    let markup = project.root.text("markup.toml").map_err(|e| e.message)?;
    if scenes.first().is_some_and(|s| s.overnight.is_some()) {
        // Overnight state checks each revision separately, allowing one requeue.
        let paths = scenes
            .iter()
            .map(|s| (&s.path, s.registered))
            .collect::<Vec<_>>();
        return crate::stage::digest(&(
            super::overnight::PROMPT_VERSION,
            vocabulary,
            book,
            markup,
            paths,
            groups,
            screen,
            verify,
            stamps,
        ))
        .map_err(|e| e.message);
    }
    crate::stage::digest(&(
        "sentence-targets-v2",
        vocabulary,
        book,
        markup,
        scenes,
        groups,
        screen,
        verify,
        stamps,
    ))
    .map_err(|e| e.message)
}

pub fn root() -> Result<PathBuf> {
    Ok(super::config::home("XDG_STATE_HOME", ".local/state")?.join("proofreading"))
}

pub(super) fn start_time(id: &str) -> Option<u64> {
    let (nanos, pid) = id.split_once('-')?;
    pid.parse::<u32>().ok()?;
    (nanos.parse::<u128>().ok()? / 1_000_000_000)
        .try_into()
        .ok()
}

pub(super) fn directory(id: &str) -> Result<PathBuf> {
    if id.is_empty() || !id.bytes().all(|c| c.is_ascii_digit() || c == b'-') {
        return Err("Invalid run ID".into());
    }
    let path = root()?.join(id);
    if !fs::symlink_metadata(&path).is_ok_and(|m| m.is_dir()) {
        return Err("Unknown run ID".into());
    }
    Ok(path)
}

pub(super) fn lock(dir: &std::path::Path, write: bool) -> Result<(fs::File, bool)> {
    let handle = fs::File::options()
        .read(true)
        .custom_flags(libc::O_DIRECTORY | libc::O_NOFOLLOW)
        .open(dir)
        .map_err(|e| e.to_string())?;
    let mode = if write { libc::LOCK_EX } else { libc::LOCK_SH };
    // SAFETY: nonblocking lock on an open directory, released on drop.
    let idle = unsafe { libc::flock(handle.as_raw_fd(), mode | libc::LOCK_NB) } == 0;
    if !idle && (write || std::io::Error::last_os_error().kind() != std::io::ErrorKind::WouldBlock)
    {
        return Err("Run is active or cannot be locked".into());
    }
    Ok((handle, idle))
}

pub fn status(id: &str, json: bool) -> Result<crate::Status> {
    let dir = directory(id)?;
    let file = dir.join("report.json");
    let (_handle, idle) = lock(&dir, false)?;
    let mut report: serde_json::Value =
        serde_json::from_slice(&fs::read(&file).map_err(|e| e.to_string())?)
            .map_err(|_| "Invalid report")?;
    if idle && report["status"] == "running" {
        report["status"] = "interrupted".into();
    }
    if json {
        println!("{report}");
    } else {
        println!(
            "Last checkpoint {} after {}s  {}",
            report["status"],
            report["elapsed_seconds"],
            file.display()
        );
        if report["overnight"].is_object() {
            let state: Checkpoint =
                serde_json::from_value(report.clone()).map_err(|_| "Invalid overnight report")?;
            if let Some(error) = report["error"].as_str() {
                println!("{error}");
            }
            state.overnight.unwrap().print(
                &state.scenes,
                &state.recoveries,
                report["groups"].as_array().ok_or("Missing groups")?.len(),
            );
            return Ok(crate::Status::Success);
        }
        for scene in report["scenes"].as_array().ok_or("Invalid report")? {
            println!(
                "{}  {} windows screened, {} findings",
                scene["path"],
                scene["screened"],
                scene["findings"]
                    .as_array()
                    .ok_or("Invalid findings")?
                    .len()
            );
        }
    }
    Ok(crate::Status::Success)
}
