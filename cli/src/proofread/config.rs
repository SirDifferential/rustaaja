use super::{
    Options, Result,
    server::{self, Worker},
};
use serde::Deserialize;
use std::{
    env, fs,
    path::{Path, PathBuf},
};

pub(super) fn home(var: &str, fallback: &str) -> Result<PathBuf> {
    env::var_os(var)
        .map(PathBuf::from)
        .filter(|p| p.is_absolute())
        .or_else(|| {
            env::var_os("HOME")
                .map(|p| PathBuf::from(p).join(fallback))
                .filter(|p| p.is_absolute())
        })
        .map(|p| p.join("rustaaja"))
        .ok_or(format!("Set {var} or HOME"))
}

#[derive(Deserialize)]
#[serde(untagged)]
enum Layers {
    Count(u32),
    Setting(String),
}

impl Layers {
    fn value(self) -> String {
        match self {
            Self::Count(n) => n.to_string(),
            Self::Setting(s) => s,
        }
    }
}

#[derive(Default, Deserialize)]
#[serde(deny_unknown_fields)]
struct Settings {
    overnight_seconds: Option<u64>,
    server: Option<PathBuf>,
    model: Option<PathBuf>,
    verifier_model: Option<PathBuf>,
    gpu_layers: Option<Layers>,
    verifier_gpu_layers: Option<Layers>,
}

// Machine settings, runtime, models and reports must stay outside the book.
pub(super) fn external(path: &Path, book: &Path) -> Result<()> {
    let mut existing = path;
    while !existing.try_exists().map_err(|e| e.to_string())? {
        existing = existing.parent().ok_or("Expected an absolute local path")?;
    }
    if existing
        .canonicalize()
        .map_err(|e| e.to_string())?
        .starts_with(book)
    {
        return Err("Keep proofreading tools, settings and state outside the project".into());
    }
    Ok(())
}

pub(super) fn workers(opts: &Options, book: &Path) -> Result<(Worker, Worker, u64)> {
    let file = home("XDG_CONFIG_HOME", ".config")?.join("proofreading.toml");
    external(&file, book)?;
    let settings: Settings = match fs::read_to_string(&file) {
        Ok(text) => toml::from_str(&text).map_err(|_| format!("Invalid {}", file.display()))?,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => Settings::default(),
        Err(e) => return Err(e.to_string()),
    };
    let server = opts
        .server
        .clone()
        .or(settings.server)
        .unwrap_or_else(|| "/usr/local/bin/llama-server".into());
    let model = opts.model.clone().or(settings.model);
    let layers = opts
        .gpu_layers
        .clone()
        .or_else(|| settings.gpu_layers.map(Layers::value))
        .unwrap_or_else(|| "16".into());
    let make = |model: PathBuf, gpu_layers: String| -> Result<Worker> {
        if gpu_layers != "auto" && gpu_layers.parse::<u32>().is_err() {
            return Err("GPU layers must be auto or a nonnegative integer".into());
        }
        let worker = Worker {
            model,
            server: server.clone(),
            batch: 128,
            gpu_layers,
        };
        server::command(&worker, Path::new("worker.sock"))?;
        external(&worker.server, book)?;
        external(&worker.model, book)?;
        Ok(worker)
    };
    let verifier = make(
        opts.verifier_model
            .clone()
            .or(settings.verifier_model)
            .or_else(|| model.clone())
            .ok_or("Supply --model with an absolute GGUF path")?,
        opts.verifier_gpu_layers
            .clone()
            .or_else(|| settings.verifier_gpu_layers.map(Layers::value))
            .unwrap_or_else(|| layers.clone()),
    )?;
    let seconds = settings.overnight_seconds.unwrap_or(12 * 60 * 60);
    if opts.overnight && !(1..=604800).contains(&seconds) {
        return Err("overnight_seconds must be between 1 and 604800".into());
    }
    // A replay never needs the screening model installed.
    let screen = if opts.reverify.is_some() {
        verifier.clone()
    } else {
        make(
            model.ok_or("Supply --model with an absolute GGUF path")?,
            layers,
        )?
    };
    Ok((screen, verifier, seconds))
}
