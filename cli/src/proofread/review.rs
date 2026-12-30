//! Saved-run operations for the desktop reader. Never load a model configuration.
use super::{
    Result, config,
    report::{self, Scene},
};
use crate::project::Dir;
use serde::{Deserialize, Serialize};
use serde_json::{Value, json};
use std::{
    collections::{BTreeMap, BTreeSet},
    fs,
    io::{Read, Write},
    os::{
        fd::AsRawFd,
        unix::fs::{MetadataExt, OpenOptionsExt},
    },
    path::{Path, PathBuf},
};

#[derive(clap::Subcommand)]
pub(super) enum Command {
    /// Manage local saved reports. Returns review JSON v1. Never starts inference.
    Review {
        /// Open a specific report.json for show, classify, resolve or reopen.
        #[arg(long)]
        report: Option<PathBuf>,
        #[command(subcommand)]
        action: Action,
    },
}

#[derive(clap::Subcommand)]
pub(super) enum Action {
    /// List this project's runs and possible legacy matches without evidence.
    List {
        /// Also list unlinked, moved and unreadable runs.
        #[arg(long)]
        all: bool,
    },
    /// Read the latest checkpoint and review state.
    Show { id: Option<String> },
    /// Explicitly link an older or moved run to the open book.
    Associate { id: String, token: String },
    /// Classify one finding from this snapshot without changing the manuscript.
    Classify {
        id: String,
        token: String,
        index: usize,
        decision: Decision,
    },
    /// Mark a correct finding addressed without changing its classification.
    Resolve {
        id: String,
        token: String,
        index: usize,
    },
    /// Undo resolution, or clear a review decision if it is not addressed.
    Reopen {
        id: String,
        token: String,
        index: usize,
    },
    /// Permanently remove a linked idle run, including extra files.
    Delete { id: String, token: String },
}

#[derive(Deserialize)]
struct Snapshot {
    version: u8,
    run_id: String,
    project_id: Option<String>,
    started_at: Option<u64>,
    checkpoint_at: Option<u64>,
    status: String,
    elapsed_seconds: u64,
    groups: Vec<Vec<String>>,
    scenes: Vec<Scene>,
    overnight: Option<Value>,
    error: Option<String>,
}

// Indexes are only valid for a particular snapshot. Persist the actual occurrence
// so resuming a run or inserting another finding cannot move a user's decision.
#[derive(Clone, Deserialize, Serialize, PartialEq, Eq, PartialOrd, Ord)]
pub(super) struct Occurrence {
    path: String,
    revision: String,
    pub(super) check: Option<String>,
    start: usize,
    end: usize,
    quote: String,
    duplicate: usize,
}

#[derive(Clone, Copy, clap::ValueEnum, Serialize, Deserialize)]
#[serde(rename_all = "kebab-case")]
pub(super) enum Decision {
    Correct,
    FalsePositive,
    Intentional,
}

#[derive(Serialize, Deserialize)]
struct Reviewed {
    #[serde(flatten)]
    occurrence: Occurrence,
    // Older reviews only recorded that the author had dealt with this occurrence.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    decision: Option<Decision>,
    #[serde(default, skip_serializing_if = "std::ops::Not::not")]
    addressed: bool,
}

#[derive(Serialize, Deserialize)]
struct State {
    version: u8,
    project_id: String,
    resolved: Vec<Reviewed>,
}

fn io(e: std::io::Error) -> String {
    e.to_string()
}

pub(super) fn project_id(root: &Dir) -> Result<String> {
    crate::stage::digest(&root.anchor().canonicalize().map_err(io)?).map_err(|e| e.message)
}

pub(super) fn read(file: &Path) -> Result<Option<Vec<u8>>> {
    const LIMIT: u64 = 64 * 1024 * 1024;
    let input = match fs::File::options()
        .read(true)
        .custom_flags(libc::O_NOFOLLOW | libc::O_NONBLOCK)
        .open(file)
    {
        Ok(f) => f,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => return Ok(None),
        Err(e) => return Err(io(e)),
    };
    let meta = input.metadata().map_err(io)?;
    if !meta.is_file() || meta.nlink() != 1 || meta.len() > LIMIT {
        return Err("Expected a private regular file up to 64 MiB".into());
    }
    let mut bytes = Vec::new();
    input.take(LIMIT + 1).read_to_end(&mut bytes).map_err(io)?;
    if bytes.len() as u64 > LIMIT {
        return Err("Report too large".into());
    }
    Ok(Some(bytes))
}

fn save(dir: &Path, lock: &fs::File, state: &State) -> Result<()> {
    atomic_json(dir, lock, "review.json", state)
}

pub(super) fn atomic_json(
    dir: &Path,
    lock: &fs::File,
    name: &str,
    state: &impl Serialize,
) -> Result<()> {
    let tmp = dir.join(format!("{name}.{}.tmp", std::process::id()));
    let mut file = fs::File::options()
        .write(true)
        .create_new(true)
        .mode(0o600)
        .open(&tmp)
        .map_err(io)?;
    let result = (|| {
        serde_json::to_writer(&mut file, state).map_err(|e| e.to_string())?;
        file.flush().and_then(|_| file.sync_all()).map_err(io)?;
        fs::rename(&tmp, dir.join(name)).map_err(io)?;
        lock.sync_all().map_err(io)
    })();
    if result.is_err() {
        let _ = fs::remove_file(tmp);
    }
    result
}

fn valid_path(path: &str) -> bool {
    (path == "dedication.txt" || path.starts_with("manuscript/") || path.starts_with("backmatter/"))
        && path.ends_with(".txt")
        && !path.contains(['\\', '\0'])
        && path.split('/').all(|c| !matches!(c, "" | "." | ".."))
}

impl Snapshot {
    fn validate(&self, id: &str) -> Result<()> {
        let mut paths = BTreeSet::new();
        if self.version != 1
            || self.run_id != id
            || self.groups.is_empty()
            || self.scenes.iter().any(|s| {
                !valid_path(&s.path)
                    || s.screened > s.windows.saturating_mul(self.groups.len())
                    || s.groups_done > self.groups.len()
                    || !paths.insert(&s.path)
                    || s.overnight.is_some() != self.overnight.is_some()
                    || s.findings.iter().any(|f| {
                        f.start_byte >= f.end_byte
                            || f.quote.is_empty()
                            || f.line == 0
                            || f.column == 0
                    })
            })
        {
            return Err("Invalid or unsupported proofreading report".into());
        }
        Ok(())
    }
}

pub(super) fn occurrences(scene: &Scene) -> impl Iterator<Item = Occurrence> + '_ {
    let mut duplicates = BTreeMap::new();
    scene.findings.iter().map(move |f| {
        let count = duplicates
            .entry((&f.check, f.start_byte, f.end_byte, &f.quote))
            .or_insert(0);
        let key = Occurrence {
            path: scene.path.clone(),
            revision: scene.revision.clone(),
            check: f.check.clone(),
            start: f.start_byte,
            end: f.end_byte,
            quote: f.quote.clone(),
            duplicate: *count,
        };
        *count += 1;
        key
    })
}

struct Book {
    root: Dir,
    id: String,
    selected: Option<PathBuf>,
    revisions: BTreeMap<String, Option<String>>,
}

impl Book {
    fn matches(&mut self, scene: &Scene) -> bool {
        if scene.revision.is_empty() {
            return false;
        }
        self.revisions
            .entry(scene.path.clone())
            .or_insert_with(|| {
                let text = self.root.text(&scene.path).ok()?;
                crate::stage::digest(&text).ok()
            })
            .as_ref()
            == Some(&scene.revision)
    }

    fn inspect(&mut self, id: &str, action: &Action) -> Result<Option<Value>> {
        let listing = matches!(action, Action::List { .. });
        let path = match &self.selected {
            Some(dir) => dir.clone(),
            None => report::directory(id)?,
        };
        let (lock, idle) = report::lock(&path, !listing && !matches!(action, Action::Show { .. }))?;
        let dir = PathBuf::from(format!("/proc/self/fd/{}", lock.as_raw_fd()));
        let explicit = self.selected.is_some();
        let (raw, snapshot, mut state, standalone) = load_snapshot(
            &dir,
            &path,
            id,
            explicit,
            matches!(action, Action::Show { .. }),
        )?;
        let id = snapshot.run_id.as_str();
        let linked = state.project_id == self.id;
        let legacy = state.project_id.is_empty();
        if !explicit && !linked && !listing && !matches!(action, Action::Associate { .. }) {
            return Err("Link this report to the project before opening it".into());
        }
        if !legacy && !linked && matches!(action, Action::List { all: false }) {
            return Ok(None);
        }
        let mut extras = BTreeSet::new();
        if !explicit {
            for entry in fs::read_dir(&dir).map_err(io)? {
                let name = entry.map_err(io)?.file_name();
                if name != "report.json" && name != "review.json" {
                    extras.insert(name.as_encoded_bytes().to_vec());
                }
            }
        }
        let token = crate::stage::digest(&(
            id,
            &self.selected,
            &self.id,
            std::str::from_utf8(&raw).map_err(|_| "Invalid report encoding")?,
            &state,
            &extras,
        ))
        .map_err(|e| e.message)?;
        let expected = match action {
            Action::List { .. } | Action::Show { .. } => None,
            Action::Associate { token, .. }
            | Action::Delete { token, .. }
            | Action::Classify { token, .. }
            | Action::Resolve { token, .. }
            | Action::Reopen { token, .. } => Some(token),
        };
        if expected.is_some_and(|t| t != &token) {
            return Err("Run changed. Refresh before trying again.".into());
        }
        if matches!(action, Action::Delete { .. }) {
            let original = lock.metadata().map_err(io)?;
            let current = fs::symlink_metadata(&path).map_err(io)?;
            if (original.dev(), original.ino()) != (current.dev(), current.ino()) {
                return Err("Run directory changed".into());
            }
            fs::remove_dir_all(&path).map_err(io)?;
            return Ok(Some(json!({"version":1,"deleted":id})));
        }
        if matches!(action, Action::Associate { .. }) {
            state.project_id = self.id.clone();
            save(&dir, &lock, &state)?;
            return Ok(Some(json!({"version":1,"associated":id})));
        }
        if let Action::Classify { index, .. }
        | Action::Resolve { index, .. }
        | Action::Reopen { index, .. } = action
        {
            let key = snapshot
                .scenes
                .iter()
                .flat_map(occurrences)
                .nth(*index)
                .ok_or("Unknown finding")?;
            let previous = state
                .resolved
                .iter_mut()
                .find(|entry| entry.occurrence == key);
            if matches!(action, Action::Resolve { .. }) {
                let Some(entry) =
                    previous.filter(|entry| matches!(entry.decision, Some(Decision::Correct)))
                else {
                    return Err("Only correct findings can be marked resolved".into());
                };
                entry.addressed = true;
                state.version = 3;
            } else if let Action::Classify { decision, .. } = action {
                state.resolved.retain(|entry| entry.occurrence != key);
                // Older clients must not silently discard labels on their next write.
                state.version = state.version.max(2);
                state.resolved.push(Reviewed {
                    occurrence: key,
                    decision: Some(*decision),
                    addressed: false,
                });
            } else if let Some(entry) = previous.filter(|entry| entry.addressed) {
                entry.addressed = false;
            } else {
                state.resolved.retain(|entry| entry.occurrence != key);
            }
            save(&dir, &lock, &state)?;
            return Ok(Some(json!({"version":1,"updated":id})));
        }
        let decisions: BTreeMap<_, _> = state
            .resolved
            .iter()
            .map(|entry| (&entry.occurrence, entry))
            .collect();
        let mut total = 0;
        let mut matches = 0;
        let mut scenes = vec![];
        let mut index = 0usize;
        let mut open = 0usize;
        let mut planned = 0usize;
        let mut screened = 0usize;
        let mut pending = 0usize;
        let mut known = true;
        for scene in &snapshot.scenes {
            let current = (!linked || !listing) && self.matches(scene);
            matches += usize::from(current);
            let required = scene
                .windows
                .checked_mul(snapshot.groups.len())
                .ok_or("Invalid window count")?;
            let complete = scene.groups_done == snapshot.groups.len()
                && scene.screened == required
                && scene.error.is_none();
            if scene.windows == 0 && !complete {
                known = false;
            }
            planned = planned
                .checked_add(required)
                .ok_or("Invalid window count")?;
            screened += scene.screened;
            let remaining = if let Some(progress) = &scene.overnight {
                scene
                    .targets
                    .values()
                    .map(BTreeSet::len)
                    .sum::<usize>()
                    .saturating_sub(progress.reviews())
            } else {
                scene
                    .candidates
                    .keys()
                    .filter(|k| !scene.verified.contains(k))
                    .count()
            };
            pending += remaining;
            let mut findings = vec![];
            for (f, key) in scene.findings.iter().zip(occurrences(scene)) {
                let review = decisions.get(&key);
                let resolved = review.is_some();
                total += 1;
                open += usize::from(!resolved);
                if !listing {
                    let mut item = json!(f);
                    item["resolved"] = json!(resolved);
                    item["decision"] = json!(review.and_then(|entry| entry.decision));
                    item["addressed"] = json!(review.is_some_and(|entry| entry.addressed));
                    item["index"] = json!(index);
                    findings.push(item);
                    index += 1;
                }
            }
            if !listing {
                scenes.push(
                    json!({"path":scene.path,"revision":scene.revision,"current":current,
                    "registered":scene.registered,"error":scene.error,"windows":scene.windows,
                    "screened":scene.screened,"planned":required,"complete":complete,
                    "pending":remaining,"unresolved":scene.unresolved.len(),
                    "gaps":scene.overnight.as_ref().map(|p|p.gaps()),"findings":findings}),
                );
            }
        }
        if !linked && matches == 0 && matches!(action, Action::List { all: false }) {
            return Ok(None);
        }
        let status = if idle && snapshot.status == "running" {
            "interrupted"
        } else {
            &snapshot.status
        };
        let mut summary = json!({"version":1,"id":id,"linked":linked,"legacy":legacy,"matching":matches,
            "token":token,"active":!idle,"status":status,"extra_files":extras.len(),
            "started_at":snapshot.started_at.or_else(||report::start_time(id)),
            "checkpoint_at":snapshot.checkpoint_at,"elapsed_seconds":snapshot.elapsed_seconds,
            "overnight":snapshot.overnight.is_some(),"files":snapshot.scenes.len(),"open":open,"total":total,
            "screened":screened,"planned":known.then_some(planned),"pending":pending});
        if !listing {
            if explicit {
                summary["standalone"] = json!(standalone);
            }
            summary["scenes"] = Value::Array(scenes);
            summary["error"] = json!(snapshot.error);
            summary["groups"] = json!(snapshot.groups);
        }
        Ok(Some(summary))
    }
}

pub(super) fn run(
    path: &Path,
    Command::Review {
        action,
        report: selected,
    }: &Command,
) -> Result<Value> {
    let root = Dir::discover(path).map_err(|e| e.message)?;
    let book_path = root.anchor().canonicalize().map_err(io)?;
    let mut book = Book {
        id: project_id(&root)?,
        root,
        selected: None,
        revisions: BTreeMap::new(),
    };
    if let Some(file) = selected {
        let id = match action {
            Action::Show { id } => id.as_deref().unwrap_or_default(),
            Action::Classify { id, .. }
            | Action::Resolve { id, .. }
            | Action::Reopen { id, .. } => id,
            _ => {
                return Err(
                    "Selected reports support only show, classify, resolve and reopen".into(),
                );
            }
        };
        let dir = selected_dir(file, &book_path)?;
        book.selected = Some(dir);
        return book.inspect(id, action)?.ok_or("Unknown report".into());
    }
    let base = report::root()?;
    config::external(&base, &book_path)?;
    let exists = base.try_exists().map_err(io)?;
    if exists
        && (!fs::symlink_metadata(&base).map_err(io)?.is_dir()
            || book_path.starts_with(base.canonicalize().map_err(io)?))
    {
        return Err("Invalid proofreading state directory".into());
    }
    if let Action::List { all } = action {
        let mut runs = vec![];
        if exists {
            for entry in fs::read_dir(&base).map_err(io)? {
                let entry = entry.map_err(io)?;
                let id = entry.file_name().to_string_lossy().into_owned();
                if report::start_time(&id).is_none() || !entry.file_type().map_err(io)?.is_dir() {
                    continue;
                }
                match book.inspect(&id, action) {
                    Ok(Some(run)) => runs.push(run),
                    Err(error) if *all => runs.push(json!({"id":id,"unreadable":error})),
                    _ => {}
                }
            }
        }
        runs.sort_by_key(|r| {
            std::cmp::Reverse((
                r["started_at"].as_u64(),
                r["id"].as_str().unwrap_or_default().to_owned(),
            ))
        });
        return Ok(json!({"version":1,"runs":runs}));
    }
    let id = match action {
        Action::Show { id: None } => return Err("Supply a run ID or --report PATH".into()),
        Action::Show { id: Some(id) }
        | Action::Classify { id, .. }
        | Action::Resolve { id, .. }
        | Action::Reopen { id, .. }
        | Action::Associate { id, .. }
        | Action::Delete { id, .. } => id,
        Action::List { .. } => unreachable!(),
    };
    if report::start_time(id).is_none() {
        return Err("Invalid run ID".into());
    }
    book.inspect(id, action)?.ok_or("Unknown run".into())
}

fn selected_dir(file: &Path, book_path: &Path) -> Result<PathBuf> {
    if file.file_name().is_none_or(|name| name != "report.json") {
        return Err("Select a report.json file".into());
    }
    let path = std::path::absolute(file).map_err(io)?;
    let dir = path.parent().ok_or("Missing report directory")?;
    if !fs::symlink_metadata(dir).map_err(io)?.is_dir() {
        return Err("Invalid report directory".into());
    }
    let dir = dir.canonicalize().map_err(io)?;
    config::external(&dir, book_path)?;

    Ok(dir)
}

fn load_snapshot(
    dir: &Path,
    path: &Path,
    id: &str,
    explicit: bool,
    allow_standalone: bool,
) -> Result<(Vec<u8>, Snapshot, State, bool)> {
    let raw = read(&dir.join("report.json"))?.ok_or("Missing report.json")?;
    let snapshot: Snapshot = serde_json::from_slice(&raw).map_err(|_| "Invalid report.json")?;

    let id = if explicit && id.is_empty() {
        &snapshot.run_id
    } else {
        id
    };
    if report::start_time(id).is_none() {
        return Err("Invalid run ID".into());
    }
    snapshot.validate(id)?;
    // A standalone copy may share a folder with unrelated files. Only a
    // run directory named after its checkpoint can own a review sidecar.
    let standalone = explicit && path.file_name().and_then(|n| n.to_str()) != Some(id);
    if standalone && !allow_standalone {
        return Err("Standalone reports are read-only".into());
    }
    let sidecar = if standalone {
        None
    } else {
        read(&dir.join("review.json"))?
    };
    let state: State = match &sidecar {
        Some(data) => serde_json::from_slice(data).map_err(|_| "Invalid review.json")?,
        None => State {
            version: 1,
            project_id: snapshot.project_id.clone().unwrap_or_default(),
            resolved: Vec::new(),
        },
    };
    if !matches!(state.version, 1..=3) {
        return Err("Unsupported review state".into());
    }

    Ok((raw, snapshot, state, standalone))
}

pub(super) struct Frozen {
    pub id: String,
    pub digest: String,
    pub scenes: Vec<Scene>,
    pub labels: BTreeMap<Occurrence, Decision>,
}

pub(super) fn freeze(root: &Dir, book: &Path, run: &str) -> Result<Frozen> {
    let explicit = Path::new(run)
        .file_name()
        .is_some_and(|s| s == "report.json");
    let path = if explicit {
        selected_dir(Path::new(run), book)?
    } else {
        config::external(&report::root()?, book)?;
        report::directory(run)?
    };
    let (lock, idle) = report::lock(&path, false)?;
    if !idle {
        return Err("Cannot replay an active scan".into());
    }
    let dir = PathBuf::from(format!("/proc/self/fd/{}", lock.as_raw_fd()));
    let (raw, snapshot, state, _) =
        load_snapshot(&dir, &path, if explicit { "" } else { run }, explicit, true)?;
    if !explicit && state.project_id != project_id(root)? {
        return Err("Link this report to the project before opening it".into());
    }
    let digest =
        crate::stage::digest(&std::str::from_utf8(&raw).map_err(|_| "Invalid report encoding")?)
            .map_err(|e| e.message)?;
    let labels = state
        .resolved
        .into_iter()
        .filter_map(|r| Some((r.occurrence, r.decision?)))
        .collect();
    Ok(Frozen {
        id: snapshot.run_id,
        digest,
        scenes: snapshot.scenes,
        labels,
    })
}
