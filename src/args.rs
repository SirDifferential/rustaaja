use clap::{Args, Parser, Subcommand, ValueEnum};
use std::path::PathBuf;

#[derive(Clone, Copy, PartialEq, ValueEnum)]
pub enum Format {
    Human,
    Ndjson,
}

#[derive(Parser)]
#[command(name = "novel", version, disable_help_subcommand = true, color = clap::ColorChoice::Never)]
pub struct Cli {
    #[arg(long, default_value = ".", value_name = "PATH")]
    pub project: PathBuf,
    #[arg(long, global = true, value_enum, default_value = "human")]
    pub format: Format,
    #[command(subcommand)]
    pub command: Command,
}

#[derive(Subcommand)]
pub enum Command {
    /// Create a new project.
    Init { directory: PathBuf },
    /// Validate the manuscript and optionally check profiles.
    Validate {
        #[arg(long)]
        strict: bool,
        #[arg(long, value_name = "NAME", conflicts_with = "all_export_profiles")]
        export_profile: Option<String>,
        #[arg(long)]
        all_export_profiles: bool,
    },
    /// Show registered and excluded paths.
    Tree,
    /// Count manuscript words.
    Stats {
        #[arg(long, conflicts_with = "by_scene")]
        by_chapter: bool,
        #[arg(long)]
        by_scene: bool,
    },
    /// Compile one target or all default profiles.
    Build(Build),
    /// Remove compiler-owned output.
    Clean,
}

#[derive(Clone, Copy, PartialEq, ValueEnum)]
pub enum Target {
    Epub,
    Odt,
    Pdf,
    All,
}

#[derive(Args)]
pub struct Build {
    #[arg(value_enum)]
    pub target: Target,
    #[arg(long, value_name = "NAME")]
    pub export_profile: Option<String>,
    #[arg(long)]
    pub strict: bool,
    #[arg(long, group="selection", value_name="LIST", value_parser=chapter_list)]
    chapters: Option<String>,
    #[arg(long, group = "selection", value_name = "PATH")]
    part: Vec<PathBuf>,
    #[arg(long, group = "selection", value_name = "PATH")]
    chapter: Vec<PathBuf>,
    #[arg(long, group = "selection", value_name = "PATH")]
    scene: Vec<PathBuf>,
}

fn chapter_list(value: &str) -> Result<String, &'static str> {
    fn number(s: &str) -> Option<usize> {
        if !s.bytes().all(|b| b.is_ascii_digit()) {
            return None;
        }
        s.parse().ok().filter(|n| *n > 0)
    }
    for item in value.split(',') {
        let (first, last) = item.split_once('-').unwrap_or((item, item));
        if !matches!((number(first),number(last)), (Some(a),Some(b)) if a <= b) {
            return Err("expected positive chapter numbers or ascending ranges, e.g. 1,3,7-10");
        }
    }
    Ok(value.to_owned())
}
