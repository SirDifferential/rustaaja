//! Explicit read-only checks share the compiler's input parser and source mapping.
#[cfg(feature = "local-proofreading")]
pub mod catalogue;
#[cfg(feature = "local-proofreading")]
mod config;
#[cfg(feature = "local-proofreading")]
mod inference;
#[cfg(feature = "local-proofreading")]
mod model;
#[cfg(feature = "local-proofreading")]
mod report;
mod rules;
#[cfg(feature = "local-proofreading")]
mod server;
mod source;

use crate::{Status, project::Project};
use std::path::Path;
#[cfg(feature = "local-proofreading")]
use std::path::PathBuf;

type Result<T> = std::result::Result<T, String>;

#[derive(clap::Args, Default)]
pub struct Options {
    /// Run deterministic checks only. Requires no model or inference software.
    #[arg(long)]
    #[cfg_attr(not(feature = "local-proofreading"), arg(required = true))]
    #[cfg_attr(feature="local-proofreading",arg(conflicts_with_all=["capabilities","resume","status","server","model","verifier_model","gpu_layers","verifier_gpu_layers","pass"]))]
    deterministic: bool,
    #[cfg(feature = "local-proofreading")]
    /// Print JSON capabilities without loading a book or worker.
    #[arg(long)]
    capabilities: bool,
    #[cfg(feature = "local-proofreading")]
    /// Resume with identical scope, settings and source revisions.
    #[arg(long, value_name = "RUN_ID")]
    resume: Option<String>,
    #[cfg(feature = "local-proofreading")]
    /// Inspect a saved run without loading a book or worker.
    #[arg(long, value_name = "RUN_ID", conflicts_with = "resume")]
    status: Option<String>,
    /// Print the versioned report as JSON.
    #[arg(long)]
    json: bool,
    #[cfg(feature = "local-proofreading")]
    /// Absolute path to a local llama-server executable.
    #[arg(long)]
    server: Option<PathBuf>,
    #[cfg(feature = "local-proofreading")]
    /// Absolute path to a GGUF screening model. Also verifies by default.
    #[arg(long)]
    model: Option<PathBuf>,
    #[cfg(feature = "local-proofreading")]
    /// Optionally switch models once before paragraph verification.
    #[arg(long)]
    verifier_model: Option<PathBuf>,
    #[cfg(feature = "local-proofreading")]
    /// Screening GPU layers (16 by default, 0 for CPU, or auto).
    #[arg(long)]
    gpu_layers: Option<String>,
    #[cfg(feature = "local-proofreading")]
    /// Defaults to the screening GPU layer setting.
    #[arg(long)]
    verifier_gpu_layers: Option<String>,
    #[cfg(feature = "local-proofreading")]
    /// Limit screening to one check from --capabilities.
    #[arg(long)]
    pass: Option<String>,
    /// Select a project-relative scene path. Repeat to combine.
    #[arg(long, conflicts_with = "chapter")]
    scene: Vec<String>,
    /// Select a project-relative chapter directory. Repeat to combine.
    #[arg(long)]
    chapter: Vec<String>,
    /// Only include enabled registered scenes.
    #[arg(long)]
    active_only: bool,
    /// Also search backmatter/.
    #[arg(long)]
    backmatter: bool,
    /// Also search dedication.txt.
    #[arg(long)]
    dedication: bool,
}

pub fn run(path: &Path, opts: &Options) -> Status {
    #[cfg(feature = "local-proofreading")]
    if !opts.deterministic {
        return model::run(path, opts);
    }
    rules::run(path, opts).unwrap_or_else(|e| {
        eprintln!("proofread: {e}");
        Status::Arguments
    })
}

/// Resolve only a unique verbatim match. A model-supplied occurrence number
/// cannot disambiguate overlapping or repeated text.
#[cfg(any(test, feature = "local-proofreading"))]
pub fn unique_quote(text: &str, quote: &str) -> Option<usize> {
    if quote.trim().is_empty() || quote.len() > 256 {
        return None;
    }
    let start = text.find(quote)?;
    let next = start + quote.chars().next()?.len_utf8();
    (!text[next..].contains(quote)).then_some(start)
}
