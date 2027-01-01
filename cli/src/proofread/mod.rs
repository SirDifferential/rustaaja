//! Explicit read-only checks share the compiler's input parser and source mapping.
#[cfg(feature = "local-proofreading")]
pub mod catalogue;
#[cfg(feature = "local-proofreading")]
mod codex;
#[cfg(feature = "local-proofreading")]
mod config;
#[cfg(feature = "local-proofreading")]
mod inference;
#[cfg(feature = "local-proofreading")]
mod model;
#[cfg(feature = "local-proofreading")]
mod overnight;
#[cfg(feature = "local-proofreading")]
use overnight::stop_worker;
#[cfg(feature = "local-proofreading")]
mod report;
#[cfg(feature = "local-proofreading")]
mod reverify;
#[cfg(feature = "local-proofreading")]
mod review;
mod rules;
#[cfg(feature = "local-proofreading")]
mod server;
mod source;
#[cfg(feature = "local-proofreading")]
mod vocabulary;

use crate::{Status, project::Project};
use std::path::Path;
#[cfg(feature = "local-proofreading")]
use std::path::PathBuf;

type Result<T> = std::result::Result<T, String>;

#[derive(clap::Args, Default)]
#[cfg_attr(
    feature = "local-proofreading",
    command(args_conflicts_with_subcommands = true)
)]
pub struct Options {
    #[cfg(feature = "local-proofreading")]
    #[command(subcommand)]
    review: Option<review::Command>,
    #[cfg(feature = "local-proofreading")]
    /// Send selected text online through authenticated Codex. Uses one request unless capped higher.
    #[arg(long, conflicts_with_all=["deterministic","server","model","verifier_model","gpu_layers","verifier_gpu_layers","cpu_fallback","capabilities","status","reverify"])]
    codex: bool,
    #[cfg(feature = "local-proofreading")]
    /// Online Codex model name. Defaults to the Codex CLI's OpenAI model.
    #[arg(long, requires = "codex")]
    codex_model: Option<String>,
    #[cfg(feature = "local-proofreading")]
    /// Maximum Codex invocations for this start or resume. Required for overnight Codex.
    #[arg(long,requires="codex",value_parser=clap::value_parser!(u32).range(1..))]
    max_requests: Option<u32>,
    #[cfg(feature = "local-proofreading")]
    /// Count online windows without launching Codex or saving a report.
    #[arg(long, requires = "codex", conflicts_with = "resume")]
    dry_run: bool,
    /// Run deterministic checks only. Requires no model or inference software.
    #[arg(long)]
    #[cfg_attr(not(feature = "local-proofreading"), arg(required = true))]
    #[cfg_attr(feature="local-proofreading",arg(conflicts_with_all=["capabilities","resume","status","server","model","verifier_model","gpu_layers","verifier_gpu_layers","pass"]))]
    deterministic: bool,
    #[cfg(feature = "local-proofreading")]
    /// Time-limited local sweep and reread, or one direct pass with --codex.
    #[arg(long, conflicts_with_all=["status","deterministic","capabilities"])]
    overnight: bool,
    #[cfg(feature = "local-proofreading")]
    /// Time available for this overnight invocation, including verification (default 43200, 12 hours).
    #[arg(long,requires="overnight",value_parser=clap::value_parser!(u64).range(1..=604800))]
    budget_seconds: Option<u64>,
    #[cfg(feature = "local-proofreading")]
    /// Permit a CPU-only retry after repeated overnight worker failures.
    #[arg(long, requires = "overnight")]
    cpu_fallback: bool,
    #[cfg(feature = "local-proofreading")]
    /// Print JSON capabilities without loading a book or worker.
    #[arg(long)]
    capabilities: bool,
    #[cfg(feature = "local-proofreading")]
    /// Compare two verifiers on saved findings only. Supply a run ID or path to report.json.
    #[arg(long, value_name="RUN_OR_REPORT", conflicts_with_all=["status","deterministic","capabilities","overnight","pass","scene","chapter","active_only","backmatter","dedication"])]
    reverify: Option<String>,
    #[cfg(feature = "local-proofreading")]
    /// Resume a scan or, with --reverify, a compatible experiment.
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
    if let Some(cmd) = &opts.review {
        return match review::run(path, cmd) {
            Ok(value) => {
                println!("{value}");
                Status::Success
            }
            Err(error) => {
                eprintln!("proofread review: {error}");
                Status::Arguments
            }
        };
    }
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
