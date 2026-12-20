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
    #[arg(long, group = "selection", value_name = "LIST")]
    chapters: Option<novel::compiler::Ranges>,
    #[arg(long, group = "selection", value_name = "PATH")]
    part: Vec<String>,
    #[arg(long, group = "selection", value_name = "PATH")]
    chapter: Vec<String>,
    #[arg(long, group = "selection", value_name = "PATH")]
    scene: Vec<String>,
}

impl Build {
    pub fn selection(self) -> novel::compiler::Selection {
        use novel::compiler::Selection;
        if let Some(ranges) = self.chapters {
            Selection::Numbers(ranges)
        } else if !self.part.is_empty() {
            Selection::Parts(self.part)
        } else if !self.chapter.is_empty() {
            Selection::Chapters(self.chapter)
        } else if !self.scene.is_empty() {
            Selection::Scenes(self.scene)
        } else {
            Selection::Full
        }
    }
}
