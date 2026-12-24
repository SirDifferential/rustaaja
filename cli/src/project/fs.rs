//! Linux filesystem boundary. Resolve one component at a time from open directories.
use std::{
    cell::RefCell,
    collections::BTreeMap,
    fs::{self, File, OpenOptions},
    io::{self, ErrorKind, Read, Write},
    os::{
        fd::AsRawFd,
        unix::fs::{MetadataExt, OpenOptionsExt},
    },
    path::{Component, Path, PathBuf},
};

use super::{Result, issue};
use crate::Diagnostic;

use libc::{O_DIRECTORY, O_NOFOLLOW, O_NONBLOCK};

pub(super) fn component(s: &str) -> bool {
    !matches!(s, "" | "." | "..") && !s.contains(['/', '\\', '\0'])
}

fn failure(path: &str, e: io::Error) -> Box<Diagnostic> {
    let code = match e.kind() {
        ErrorKind::NotFound | ErrorKind::NotADirectory => "E0103",
        ErrorKind::AlreadyExists => "E0603",
        _ if e.raw_os_error() == Some(libc::ELOOP) => "E0106",
        _ => "E0601",
    };
    issue(code, path, e.to_string())
}

// Retain the identity and change time of inputs as first opened. This
// catches edits during external validation without retaining file contents.
#[derive(PartialEq, Eq)]
struct Stamp {
    device: u64,
    inode: u64,
    seconds: i64,
    nanos: i64,
}
impl From<&fs::Metadata> for Stamp {
    fn from(m: &fs::Metadata) -> Self {
        Self {
            device: m.dev(),
            inode: m.ino(),
            seconds: m.ctime(),
            nanos: m.ctime_nsec(),
        }
    }
}
pub(crate) struct Dir {
    handle: File,
    opened: RefCell<BTreeMap<String, Option<Stamp>>>,
}

impl Dir {
    fn new(handle: File) -> Self {
        Self {
            handle,
            opened: RefCell::default(),
        }
    }

    pub(crate) fn check_location(&self, path: &Path) -> Result<()> {
        let same = self.handle.metadata().and_then(|a| {
            fs::symlink_metadata(path).map(|b| (a.dev(), a.ino()) == (b.dev(), b.ino()))
        });
        if !matches!(same, Ok(true)) {
            return Err(issue(
                "E0603",
                "build",
                "directory replaced during operation",
            ));
        }
        Ok(())
    }

    pub(crate) fn unchanged(&self) -> Result<()> {
        for (path, before) in self.opened.borrow().iter() {
            let conflict = || issue("E0603", path, "file changed during build");
            let current = if self.exists(path)? {
                let file = self.open_regular(path).map_err(|_| conflict())?;
                Some(Stamp::from(&file.metadata().map_err(|_| conflict())?))
            } else {
                None
            };
            if &current != before {
                return Err(conflict());
            }
        }
        Ok(())
    }

    pub(crate) fn watch_optional(&self, name: &str) -> Result<bool> {
        if self.exists(name)? {
            self.open(name)?;
            Ok(true)
        } else {
            self.opened.borrow_mut().entry(name.into()).or_insert(None);
            Ok(false)
        }
    }

    pub(crate) fn anchor(&self) -> PathBuf {
        PathBuf::from(format!("/proc/self/fd/{}", self.handle.as_raw_fd()))
    }

    fn from_path(path: &Path, create: bool) -> Result<Self> {
        if path.as_os_str().is_empty() || path.to_str().is_none() {
            return Err(issue("E0103", "", "expected a UTF-8 directory path"));
        }
        // Never create a directory that is merely traversed on the way to
        // a different init destination (for example missing/../existing).
        let mut components = path.components().peekable();
        let base = if path.is_absolute() { "/" } else { "." };
        let mut dir = Self::new(File::open(base).map_err(|e| failure("", e))?);
        while let Some(item) = components.next() {
            match item {
                Component::RootDir | Component::CurDir => continue,
                Component::ParentDir => dir = dir.child("..", false)?,
                Component::Normal(name) => {
                    let make = create && !components.clone().any(|c| c == Component::ParentDir);
                    dir = dir.child(&name.to_string_lossy(), make)?;
                }
                _ => return Err(issue("E0103", "", "invalid directory prefix")),
            }
        }
        Ok(dir)
    }

    pub(crate) fn child(&self, name: &str, create: bool) -> Result<Self> {
        let path = self.anchor().join(name);
        if create {
            if let Err(e) = fs::create_dir(&path) {
                if e.kind() != ErrorKind::AlreadyExists {
                    return Err(failure(name, e));
                }
            }
        }
        if path.is_symlink() {
            return Err(issue("E0106", name, "symlink is forbidden"));
        }
        File::options()
            .read(true)
            .custom_flags(O_DIRECTORY | O_NOFOLLOW)
            .open(path)
            .map(Self::new)
            .map_err(|e| failure(name, e))
    }

    pub fn discover(start: &Path) -> Result<Self> {
        let mut dir = Self::from_path(start, false)?;
        loop {
            if dir.exists("book.toml")? {
                return Ok(dir);
            }
            let parent = dir.child("..", false)?;
            let id = |d: &Self| {
                d.handle
                    .metadata()
                    .map(|m| (m.dev(), m.ino()))
                    .map_err(|e| failure("", e))
            };
            if id(&dir)? == id(&parent)? {
                return Err(issue(
                    "E0103",
                    "book.toml",
                    "no project found in this directory or its ancestors",
                ));
            }
            dir = parent;
        }
    }

    pub fn folder(&self, relative: &str) -> Result<Self> {
        let mut dir = Self::new(self.handle.try_clone().map_err(|e| failure(relative, e))?);
        for name in relative.split('/') {
            if !component(name) {
                return Err(issue("E0106", relative, "invalid path component"));
            }
            dir = dir.child(name, false).map_err(|mut e| {
                e.file = Some(relative.into());
                e
            })?;
        }
        Ok(dir)
    }

    fn leaf(&self, relative: &str) -> Result<(Self, PathBuf)> {
        let (parent, name) = match relative.rsplit_once('/') {
            Some((dir, name)) => (self.folder(dir)?, name),
            None => (
                Self::new(self.handle.try_clone().map_err(|e| failure(relative, e))?),
                relative,
            ),
        };
        if !component(name) {
            return Err(issue("E0106", relative, "invalid path component"));
        }
        let path = parent.anchor().join(name);
        Ok((parent, path))
    }

    /// Reopen parents without following links, including during failed builds.
    pub(crate) fn discard_member(&self, relative: &str) {
        if let Ok((_parent, path)) = self.leaf(relative) {
            let _ = fs::remove_file(path);
        }
    }

    pub fn exists(&self, name: &str) -> Result<bool> {
        let (_parent, path) = self.leaf(name)?;
        match fs::symlink_metadata(path) {
            Ok(m) if m.is_symlink() => Err(issue("E0106", name, "symlink is forbidden")),
            Ok(_) => Ok(true),
            Err(e) if e.kind() == ErrorKind::NotFound => Ok(false),
            Err(e) => Err(failure(name, e)),
        }
    }

    pub fn open(&self, relative: &str) -> Result<File> {
        let file = self.open_regular(relative)?;
        let stamp = Stamp::from(&file.metadata().map_err(|e| failure(relative, e))?);
        self.opened
            .borrow_mut()
            .entry(relative.into())
            .or_insert(Some(stamp));
        Ok(file)
    }

    fn open_regular(&self, relative: &str) -> Result<File> {
        let (_parent, path) = self.leaf(relative)?;
        let check = |m: fs::Metadata| {
            if m.is_symlink() || m.nlink() > 1 {
                Err(issue(
                    "E0106",
                    relative,
                    "symlinks and file aliases are forbidden",
                ))
            } else if !m.is_file() {
                Err(issue("E0103", relative, "expected a regular file"))
            } else {
                Ok(())
            }
        };
        check(fs::symlink_metadata(&path).map_err(|e| failure(relative, e))?)?;
        let file = File::options()
            .read(true)
            .custom_flags(O_NOFOLLOW | O_NONBLOCK)
            .open(path)
            .map_err(|e| failure(relative, e))?;
        check(file.metadata().map_err(|e| failure(relative, e))?)?;
        Ok(file)
    }

    pub fn bytes(&self, relative: &str) -> Result<Vec<u8>> {
        let mut bytes = Vec::new();
        self.open(relative)?
            .read_to_end(&mut bytes)
            .map_err(|e| failure(relative, e))?;
        Ok(bytes)
    }

    pub fn text(&self, relative: &str) -> Result<String> {
        String::from_utf8(self.bytes(relative)?)
            .map_err(|_| issue("E0201", relative, "invalid UTF-8"))
    }

    pub fn entries(&self) -> Result<Vec<(String, fs::FileType)>> {
        let mut entries = vec![];
        for entry in fs::read_dir(self.anchor()).map_err(|e| failure("", e))? {
            let item = entry.map_err(|e| failure("", e))?;
            let name = item
                .file_name()
                .into_string()
                .map_err(|_| issue("E0103", "", "non-UTF-8 filename"))?;
            let kind = item.file_type().map_err(|e| failure(&name, e))?;
            entries.push((name, kind));
        }
        entries.sort_by(|a, b| a.0.cmp(&b.0));
        Ok(entries)
    }

    fn write_new(&self, relative: &str, contents: &str) -> Result<()> {
        let (_parent, path) = self.leaf(relative)?;
        OpenOptions::new()
            .write(true)
            .create_new(true)
            .open(path)
            .and_then(|mut file| file.write_all(contents.as_bytes()))
            .map_err(|e| failure(relative, e))
    }
}

pub fn init(path: &Path) -> Result<()> {
    let dir = Dir::from_path(path, true)?;
    if fs::read_dir(dir.anchor())
        .map_err(|e| failure("", e))?
        .next()
        .is_some()
    {
        return Err(issue(
            "E0603",
            "",
            "init requires a nonexistent or empty directory",
        ));
    }
    for relative in [
        "manuscript/part-one/chapter-one",
        "backmatter",
        "assets",
        "assets/images",
        "assets/fonts",
        "export-profiles",
    ] {
        let mut parent = Dir::new(dir.handle.try_clone().map_err(|e| failure(relative, e))?);
        for component in relative.split('/') {
            parent = parent.child(component, true)?;
        }
    }
    for (name, data) in [
        ("structure.toml", include_str!("templates/structure.toml")),
        ("markup.toml", include_str!("templates/markup.toml")),
        ("manuscript/part-one/chapter-one/scene-one.txt", ""),
        (".gitignore", "/build/\n/.rustaaja-gui/stats.toml\n"),
    ] {
        dir.write_new(name, data)?;
    }
    for (name, header) in [
        ("epub", "target = \"epub\"\n"),
        ("odt", "target = \"odt\"\n"),
        ("paperback", include_str!("templates/paperback.toml")),
    ] {
        dir.write_new(
            &format!("export-profiles/{name}.toml"),
            &format!("{header}\n{}", include_str!("templates/styles.toml")),
        )?;
    }
    // Project discovery only sees a complete starter.
    dir.write_new("book.toml", include_str!("templates/book.toml"))
}
