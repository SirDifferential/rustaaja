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
    Command::new(tool)
        .current_dir(dir)
        .args(args)
        .env("TZ", "UTC")
        .env("LC_ALL", "C.UTF-8")
        .env_remove("TYPST_FONT_PATHS")
        .env_remove("TYPST_ROOT")
        .env_remove("ZIPOPT")
        .env_remove("UNZIP")
        .env_remove("UNZIPOPT")
        .output()
        .map_err(|e| tool_error(tool, e))
}

pub(super) fn digest(value: &impl Serialize) -> Result<String> {
    let mut child = Command::new("sha256sum")
        .stdin(Stdio::piped())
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

pub struct Stage<'a> {
    archive: &'static str,
    mime: &'static [u8],
    folder: &'static str,
    project: &'a Project,
    build: Dir,
    _lock: File,
    dir: PathBuf,
    staging: Dir,
    entry: PathBuf,
    index: Index,
    name: String,
    members: Vec<String>,
    checked: bool,
    proof: Option<pdf::Proof>,
    pub warnings: Vec<Diagnostic>,
}

impl Drop for Stage<'_> {
    fn drop(&mut self) {
        // Only compiler-generated members in our own private staging area.
        for path in self.members.iter().map(String::as_str).chain([
            "list",
            "report.json",
            self.archive,
            "index",
        ]) {
            let _ = fs::remove_file(self.dir.join(path));
        }
        for path in [self.folder, "META-INF"] {
            let _ = fs::remove_dir(self.dir.join(path));
        }
        let _ = fs::remove_dir(&self.entry);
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
        let name = if doc.partial {
            format!("{profile}-partial-{}.{target}", &digest(&owner)?[..16])
        } else {
            format!("{profile}.{target}")
        };
        let build = project.root.child("build", true)?;
        let lock = File::open(build.anchor()).map_err(io_error)?;
        // SAFETY: the live directory descriptor stays open through publication.
        if unsafe { libc::flock(lock.as_raw_fd(), libc::LOCK_EX | libc::LOCK_NB) } != 0 {
            return Err(conflict("build directory is locked"));
        }
        let mut index: Index = if build.watch_optional(MANIFEST)? {
            serde_json::from_slice(&build.bytes(MANIFEST)?)
                .map_err(|_| conflict("invalid output ownership manifest"))?
        } else {
            Index {
                version: 1,
                outputs: BTreeMap::new(),
            }
        };
        if index.version != 1 || index.outputs.get(&name).is_some_and(|o| o != &owner) {
            return Err(conflict("output ownership or selection conflict"));
        }
        if build.watch_optional(&name)? && !index.outputs.contains_key(&name) {
            return Err(conflict("refusing to overwrite an unowned output"));
        }
        index.outputs.insert(name.clone(), owner);
        let stage_name = format!(".novel-stage-{}", std::process::id());
        let entry = build.anchor().join(&stage_name);
        fs::DirBuilder::new()
            .mode(0o700)
            .create(&entry)
            .map_err(|e| conflict(format!("cannot create private staging directory: {e}")))?;
        let staging = build.child(&stage_name, false)?;
        let dir = staging.anchor();
        let mut stage = Self {
            archive,
            mime,
            folder,
            staging,
            entry,
            project,
            build,
            _lock: lock,
            dir,
            index,
            name,
            members: vec!["mimetype".into()],
            checked: false,
            proof: None,
            warnings: vec![],
        };
        if doc.profile.target == Target::Pdf {
            stage.members.clear();
            stage.proof = Some(pdf::compile(
                project,
                doc,
                &stage.dir,
                &mut stage.members,
                &mut stage.warnings,
            )?);
            return Ok(stage);
        }
        let (files, warnings) = if doc.profile.target == Target::Epub {
            let (package, warnings) = epub::Package::render(project, doc)?;
            (package.files, warnings)
        } else {
            odt::render(project, doc)?
        };
        stage.warnings = warnings;
        stage.pack(files)?;
        Ok(stage)
    }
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
            .stdin(File::open(self.dir.join("list")).map_err(io_error)?)
            .output()
            .map_err(|e| tool_error("zip", e))?;
        if !first.status.success() || !rest.status.success() {
            return Err(issue("E0501", "", "Info-ZIP packaging failed"));
        }
        Ok(())
    }

    pub fn verify(&mut self) -> Result<()> {
        self.checked = false;
        if let Some(proof) = &self.proof {
            self.staging.open(self.archive)?;
            proof.verify(&self.dir, &mut self.warnings)?;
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
            epub::verify(&self.dir, &self.members, &mut self.warnings)?
        }
        self.checked = true;
        Ok(())
    }
    pub fn publish(self) -> Result<String> {
        if !self.checked {
            return Err(invalid("artifact has not passed verification"));
        }
        let data = serde_json::to_vec_pretty(&self.index)
            .map_err(|_| conflict("cannot encode output index"))?;
        write(&self.dir.join("index"), &data)?;
        self.project.root.unchanged()?;
        self.build.unchanged()?;
        self.staging.unchanged()?;
        // Commit ownership first so no successful rename can leave a new
        // artifact untracked. A failed last rename leaves the old bytes intact.
        fs::rename(self.dir.join("index"), self.build.anchor().join(MANIFEST)).map_err(io_error)?;
        fs::rename(
            self.dir.join(self.archive),
            self.build.anchor().join(&self.name),
        )
        .map_err(io_error)?;
        Ok(format!("build/{}", self.name))
    }
}
