use crate::{
    Diagnostic,
    compiler::ResolvedDocument,
    project::{
        Dir, Project, Result, issue,
        profile::{Target, valid_slug},
    },
};
use crate::{epub, odt, pdf};
use serde::{Deserialize, Serialize};
use std::{
    collections::BTreeMap,
    fs::{self, File},
    io::{self, Read, Write},
    os::unix::{
        fs::{DirBuilderExt, OpenOptionsExt},
        io::AsRawFd,
    },
    path::{Path, PathBuf},
    process::{Command, Output, Stdio},
    time::{Duration, UNIX_EPOCH},
};

const MANIFEST: &str = ".novel-outputs.json";
const EPUB_MIME: &[u8] = b"application/epub+zip";
const CHECKER: &str = "EPUBCheck v5.2.1";

fn io_error(e: io::Error) -> Box<Diagnostic> {
    issue("E0601", "build", e.to_string())
}
pub(crate) fn invalid(message: impl Into<String>) -> Box<Diagnostic> {
    issue("E0502", "", message)
}
fn conflict(message: impl Into<String>) -> Box<Diagnostic> {
    issue("E0603", "build", message)
}
fn tool_error(tool: &str, e: io::Error) -> Box<Diagnostic> {
    issue("E0602", "", format!("cannot run {tool}: {e}"))
}

pub(crate) fn run(dir: &Path, tool: &str, args: &[&str]) -> Result<Output> {
    // Only keep stdout when it carries data (XML, JSON, member bytes, etc.).
    // Drain diagnostic pipes even after reaching the reporting limit.
    let discard = matches!(tool, "zip")
        || tool == "epubcheck" && !args.contains(&"--version")
        || tool == "typst" && args.first() == Some(&"compile")
        || tool == "xmllint" && args.contains(&"--noout")
        || args.contains(&"-tqq");
    let mut child = Command::new(tool)
        .stdin(Stdio::null())
        .stdout(if discard {
            Stdio::null()
        } else {
            Stdio::piped()
        })
        .stderr(Stdio::piped())
        .current_dir(dir)
        .args(args)
        .env("TZ", "UTC")
        .env("LC_ALL", "C.UTF-8")
        .env_remove("TYPST_FONT_PATHS")
        .env_remove("TYPST_ROOT")
        .env_remove("ZIPOPT")
        .env_remove("UNZIP")
        .env_remove("UNZIPOPT")
        .spawn()
        .map_err(|e| tool_error(tool, e))?;
    let mut pipe = child.stderr.take().unwrap();
    let drain = std::thread::Builder::new()
        .spawn(move || {
            let mut bytes = Vec::new();
            pipe.by_ref().take(16384).read_to_end(&mut bytes)?;
            io::copy(&mut pipe, &mut io::sink())?;
            Ok::<_, io::Error>(bytes)
        })
        .map_err(|e| {
            let _ = child.kill();
            let _ = child.wait();
            io_error(e)
        })?;
    let mut result = child.wait_with_output().map_err(io_error)?;
    result.stderr = drain
        .join()
        .map_err(|_| issue("E0901", "", "tool diagnostic reader failed"))?
        .map_err(io_error)?;
    Ok(result)
}

pub(super) fn digest(value: &impl Serialize) -> Result<String> {
    let mut child = Command::new("sha256sum")
        .stdin(Stdio::piped())
        .stderr(Stdio::null())
        .stdout(Stdio::piped())
        .spawn()
        .map_err(|e| tool_error("sha256sum", e))?;
    let written = serde_json::to_writer(child.stdin.take().unwrap(), value);
    let output = child.wait_with_output().map_err(io_error)?;
    if written.is_err()
        || !output.status.success()
        || output.stdout.len() < 64
        || !output.stdout[..64].iter().all(u8::is_ascii_hexdigit)
    {
        return Err(issue("E0501", "", "sha256sum failed"));
    }
    Ok(String::from_utf8_lossy(&output.stdout[..64]).into_owned())
}

#[derive(Serialize, Deserialize, PartialEq, Eq)]
#[serde(deny_unknown_fields)]
struct Owner {
    target: String,
    profile: String,
    selection: Option<Vec<String>>,
}

#[derive(Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
struct Index {
    version: u8,
    outputs: BTreeMap<String, Owner>,
}

impl Owner {
    fn filename(&self) -> Result<String> {
        if !valid_slug(&self.profile) || !matches!(self.target.as_str(), "epub" | "odt" | "pdf") {
            return Err(conflict("invalid profile or target in ownership manifest"));
        }
        let suffix = if let Some(paths) = &self.selection {
            if paths.is_empty()
                || paths.iter().any(|path| {
                    !path.starts_with("manuscript/")
                        || path.split('/').count() != 4
                        || path
                            .split('/')
                            .any(|s| matches!(s, "" | "." | "..") || s.contains(['\\', '\0']))
                })
            {
                return Err(conflict("invalid selection in ownership manifest"));
            }
            format!("-partial-{}", &digest(self)?[..16])
        } else {
            String::new()
        };
        Ok(format!("{}{suffix}.{}", self.profile, self.target))
    }
}

struct Workspace {
    build: Dir,
    _lock: File,
    index: Index,
}

impl Workspace {
    fn lock(build: Dir) -> Result<Self> {
        let lock = File::open(build.anchor()).map_err(io_error)?;
        // SAFETY: the live directory descriptor stays open through publication or cleanup.
        if unsafe { libc::flock(lock.as_raw_fd(), libc::LOCK_EX | libc::LOCK_NB) } != 0 {
            return Err(conflict("build directory is locked"));
        }
        let index: Index = if build.watch_optional(MANIFEST)? {
            serde_json::from_slice(&build.bytes(MANIFEST)?)
                .map_err(|_| conflict("invalid output ownership manifest"))?
        } else {
            Index {
                version: 1,
                outputs: BTreeMap::new(),
            }
        };
        if index.version != 1 {
            return Err(conflict("invalid ownership manifest version"));
        }
        for (name, owner) in &index.outputs {
            if *name != owner.filename()? {
                return Err(conflict("invalid output name or selection fingerprint"));
            }
        }
        Ok(Self {
            build,
            _lock: lock,
            index,
        })
    }

    fn unchanged(&self, root: &Dir) -> Result<()> {
        root.unchanged()?;
        self.build.check_location(&root.anchor().join("build"))?;
        self.build.unchanged()
    }
}

/// Report each successful unlink even if the filesystem fails mid-clean.
/// A stale staging directory has no verifiable owner and needs manual review.
pub fn clean(path: &Path, removed: &mut Vec<String>) -> Result<()> {
    let root = Dir::discover(path)?;
    root.open("book.toml")?;
    if !root.exists("build")? {
        return Ok(());
    }
    let workspace = Workspace::lock(root.child("build", false)?)?;
    let build = &workspace.build;
    let mut files = vec![];
    let mut manifest = false;
    for (name, _) in build.entries()? {
        if name == MANIFEST {
            manifest = true;
        } else if workspace.index.outputs.contains_key(&name) {
            build.open(&name)?;
            files.push(name);
        } else {
            return Err(conflict(format!(
                "unrecognized build entry {name:?}, inspect and move it manually before cleaning"
            )));
        }
    }
    workspace.unchanged(&root)?;
    if manifest {
        files.push(MANIFEST.into());
    }
    for name in files {
        fs::remove_file(build.anchor().join(&name)).map_err(io_error)?;
        removed.push(format!("build/{name}"));
    }
    Ok(())
}

pub struct Stage<'a> {
    project: &'a Project,
    artifacts: Vec<Artifact>,
    workspace: Workspace,
    pub warnings: Vec<Diagnostic>,
}

struct Artifact {
    archive: &'static str,
    mime: &'static [u8],
    folder: &'static str,
    dir: PathBuf,
    staging: Dir,
    entry: PathBuf,
    name: String,
    members: Vec<String>,
    checked: bool,
    proof: Option<pdf::Proof>,
}

impl Drop for Artifact {
    fn drop(&mut self) {
        // Only compiler-generated members in our own private staging area.
        for path in self.members.iter().map(String::as_str).chain([
            "list",
            "report.json",
            self.archive,
            "index",
        ]) {
            self.staging.discard_member(path);
        }
        for path in [self.folder, "META-INF"] {
            let _ = fs::remove_dir(self.dir.join(path));
        }
        if self.staging.check_location(&self.entry).is_ok() {
            let _ = fs::remove_dir(&self.entry);
        }
    }
}

pub(crate) fn write(path: &Path, data: &[u8]) -> Result<()> {
    let mut file = File::options()
        .write(true)
        .create_new(true)
        .mode(0o600)
        .open(path)
        .map_err(io_error)?;
    file.write_all(data).map_err(io_error)?;
    file.set_modified(UNIX_EPOCH + Duration::from_secs(946684800))
        .map_err(io_error)
}

impl<'a> Stage<'a> {
    pub fn create(project: &'a Project, profile: &str, doc: &ResolvedDocument) -> Result<Self> {
        let mut batch = Self {
            project,
            workspace: Workspace::lock(project.root.child("build", true)?)?,
            artifacts: Vec::new(),
            warnings: Vec::new(),
        };
        batch.add(profile, doc)?;
        Ok(batch)
    }

    pub fn add(&mut self, profile: &str, doc: &ResolvedDocument) -> Result<()> {
        let project = self.project;
        if !valid_slug(profile) {
            return Err(issue("E0302", "", "invalid profile name"));
        }
        let (target, archive, mime, folder) = match doc.profile.target {
            Target::Odt => ("odt", "book.odt", odt::MIME.as_bytes(), "Pictures"),
            Target::Epub => ("epub", "book.epub", EPUB_MIME, "EPUB"),
            Target::Pdf => ("pdf", "book.pdf", &b""[..], "fonts"),
        };
        if doc.profile.target == Target::Epub {
            let version = run(Path::new("."), "epubcheck", &["--version"])?;
            if !version.status.success()
                || String::from_utf8_lossy(&version.stdout).trim() != CHECKER
            {
                return Err(issue(
                    "E0602",
                    "",
                    format!("expected {CHECKER} with Java available"),
                ));
            }
        }
        let owner = Owner {
            target: target.into(),
            profile: profile.into(),
            selection: doc.partial.then(|| {
                doc.sections
                    .iter()
                    .flat_map(|s| &s.scenes)
                    .map(|s| s.path.clone())
                    .collect()
            }),
        };
        let name = owner.filename()?;
        let build = &self.workspace.build;
        let index = &mut self.workspace.index;
        if index.outputs.get(&name).is_some_and(|o| o != &owner)
            || self.artifacts.iter().any(|a| a.name == name)
        {
            return Err(conflict("output ownership or selection conflict"));
        }
        if build.watch_optional(&name)? && !index.outputs.contains_key(&name) {
            return Err(conflict("refusing to overwrite an unowned output"));
        }
        let stage_name = format!(".novel-stage-{}-{target}", std::process::id());
        let entry = build.anchor().join(&stage_name);
        fs::DirBuilder::new()
            .mode(0o700)
            .create(&entry)
            .map_err(|e| conflict(format!("cannot create private staging directory: {e}")))?;
        let staging = build.child(&stage_name, false)?;
        let dir = staging.anchor();
        let mut stage = Artifact {
            archive,
            mime,
            folder,
            staging,
            entry,
            dir,
            name,
            members: vec![],
            checked: false,
            proof: None,
        };
        if doc.profile.target == Target::Pdf {
            stage.proof = Some(pdf::compile(
                project,
                doc,
                &stage.dir,
                &mut stage.members,
                &mut self.warnings,
            )?);
        } else {
            let (files, warnings) = if doc.profile.target == Target::Epub {
                let (package, warnings) = epub::Package::render(project, doc)?;
                (package.files, warnings)
            } else {
                odt::render(project, doc)?
            };
            self.warnings.extend(warnings);
            stage.members.push("mimetype".into());
            stage.pack(files)?;
        }
        index.outputs.insert(stage.name.clone(), owner);
        self.artifacts.push(stage);
        Ok(())
    }

    pub fn verify(&mut self) -> Result<()> {
        for artifact in &mut self.artifacts {
            artifact.verify(&mut self.warnings)?;
        }
        Ok(())
    }

    /// The caller can report exactly which files were installed on a late I/O error.
    pub fn publish(self, committed: &mut Vec<String>) -> Result<()> {
        let workspace = &self.workspace;
        let data = serde_json::to_vec_pretty(&workspace.index)
            .map_err(|_| conflict("cannot encode output index"))?;
        let index = self.artifacts[0].dir.join("index");
        write(&index, &data)?;
        for artifact in &self.artifacts {
            if !artifact.checked {
                return Err(invalid("artifact has not passed verification"));
            }
            artifact.staging.check_location(&artifact.entry)?;
            artifact.staging.unchanged()?;
        }
        workspace.unchanged(&self.project.root)?;
        let build = workspace.build.anchor();
        // Install ownership first. A failed rename can leave a reserved entry.
        fs::rename(index, build.join(MANIFEST)).map_err(io_error)?;
        install(
            &build,
            self.artifacts
                .iter()
                .map(|a| (a.dir.join(a.archive), a.name.as_str())),
            committed,
        )
    }
}

fn install<'a>(
    build: &Path,
    files: impl Iterator<Item = (PathBuf, &'a str)>,
    committed: &mut Vec<String>,
) -> Result<()> {
    for (from, name) in files {
        fs::rename(from, build.join(name)).map_err(io_error)?;
        committed.push(format!("build/{name}"));
    }
    Ok(())
}

#[test]
fn late_rename_reports_only_installed_files() {
    let dir =
        Path::new(env!("CARGO_MANIFEST_DIR")).join(format!("target/rename-{}", std::process::id()));
    fs::create_dir(&dir).unwrap();
    fs::write(dir.join("new"), b"new").unwrap();
    fs::write(dir.join("second"), b"old").unwrap();
    let mut paths = Vec::new();
    let files = [(dir.join("new"), "first"), (dir.join("missing"), "second")];
    assert_eq!(
        install(&dir, files.into_iter(), &mut paths)
            .unwrap_err()
            .code,
        "E0601"
    );
    assert_eq!(paths, ["build/first"]);
    assert_eq!(fs::read(dir.join("second")).unwrap(), b"old");
    fs::remove_dir_all(&dir).unwrap();
}

impl Artifact {
    fn pack(&mut self, files: BTreeMap<String, Vec<u8>>) -> Result<()> {
        for folder in [self.folder, "META-INF"] {
            fs::create_dir(self.dir.join(folder)).map_err(io_error)?
        }
        write(&self.dir.join("mimetype"), self.mime)?;
        for (name, data) in files {
            self.members.push(name.clone());
            write(&self.dir.join(name), &data)?;
        }
        write(
            &self.dir.join("list"),
            self.members[1..].join("\n").as_bytes(),
        )?;
        let first = run(
            &self.dir,
            "zip",
            &["-X", "-q", "-0", self.archive, "mimetype"],
        )?;
        let rest = Command::new("zip")
            .current_dir(&self.dir)
            .env_remove("ZIPOPT")
            .env("TZ", "UTC")
            .args(["-X", "-q", "-9", self.archive, "-@"])
            .stdout(Stdio::null())
            .stderr(Stdio::null())
            .stdin(File::open(self.dir.join("list")).map_err(io_error)?)
            .output()
            .map_err(|e| tool_error("zip", e))?;
        if !first.status.success() || !rest.status.success() {
            return Err(issue("E0501", "", "Info-ZIP packaging failed"));
        }
        Ok(())
    }

    fn verify(&mut self, warnings: &mut Vec<Diagnostic>) -> Result<()> {
        self.checked = false;
        if let Some(proof) = &self.proof {
            self.staging.open(self.archive)?;
            proof.verify(&self.dir, warnings)?;
            self.checked = true;
            return Ok(());
        }
        let mut header = vec![0; 38 + self.mime.len()];
        self.staging
            .open(self.archive)?
            .read_exact(&mut header)
            .map_err(io_error)?;
        if &header[..4] != b"PK\x03\x04"
            || header[8..10] != [0, 0]
            || header[18..22] != (self.mime.len() as u32).to_le_bytes()
            || header[26..30] != [8, 0, 0, 0]
            || &header[30..38] != b"mimetype"
            || &header[38..] != self.mime
        {
            return Err(invalid("invalid ZIP mimetype entry"));
        }
        let listing = run(&self.dir, "unzip", &["-Z1", self.archive])?;
        if !listing.status.success()
            || String::from_utf8_lossy(&listing.stdout)
                .lines()
                .ne(self.members.iter().map(String::as_str))
            || !run(&self.dir, "unzip", &["-tqq", self.archive])?
                .status
                .success()
        {
            return Err(invalid("ZIP member list or integrity check failed"));
        }
        if self.archive == "book.odt" {
            odt::verify(&self.dir, &self.members)?;
        } else {
            epub::verify(&self.dir, &self.members, warnings)?
        }
        self.checked = true;
        Ok(())
    }
}
