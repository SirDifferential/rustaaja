use clap::{Args, Parser, Subcommand, ValueEnum};
use std::path::PathBuf;

#[derive(Clone, Copy, PartialEq, ValueEnum)]
pub enum Format {
    Human,
    Ndjson,
}

/// Compile a plain-text novel to EPUB, editable ODT or paperback PDF.
#[derive(Parser)]
#[command(name = "rustaaja-cli", version, after_help = "Diagnostics: rustaaja-cli --test-crash deliberately panics. Use this flag alone.", disable_help_subcommand = true, color = clap::ColorChoice::Never)]
pub struct Cli {
    /// Start project discovery here and search upwards for book.toml.
    #[arg(long, default_value = ".", value_name = "PATH")]
    pub project: PathBuf,
    /// Choose human output or a stream of NDJSON v1 events.
    #[arg(long, global = true, value_enum, default_value = "human")]
    pub format: Format,
    #[command(subcommand)]
    pub command: Command,
}

#[derive(Subcommand)]
pub enum Command {
    /// Check saved manuscript text for possible errors without editing it.
    #[command(
        after_help = "To check another project, run rustaaja-cli --project /path/to/project proofread --deterministic"
    )]
    Proofread(Box<novel::proofread::Options>),
    /// Create a new project.
    Init { directory: PathBuf },
    /// Validate the manuscript and optionally check profiles.
    Validate {
        /// Fail on warnings.
        #[arg(long)]
        strict: bool,
        /// Use this profile name from export-profiles/ without the .toml suffix.
        #[arg(long, value_name = "NAME", conflicts_with = "all_export_profiles")]
        export_profile: Option<String>,
        /// Check every export profile, including the paperback ISBN and fonts.
        #[arg(long)]
        all_export_profiles: bool,
    },
    /// Show registered and excluded paths.
    Tree,
    /// Count manuscript words.
    Stats {
        /// Include individual chapter counts.
        #[arg(long, conflicts_with = "by_scene")]
        by_chapter: bool,
        /// Include individual scene counts.
        #[arg(long)]
        by_scene: bool,
    },
    /// Compile one target or all default profiles.
    #[command(
        after_help = "Use one selection kind per build. A selection keeps chapter numbers and omits front matter, part headings and back matter. All active scenes are validated. Outputs go under build/."
    )]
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
    /// Use a named profile for a single target. Omit for all.
    #[arg(long, value_name = "NAME")]
    pub export_profile: Option<String>,
    /// Stop before publication on any warning.
    #[arg(long)]
    pub strict: bool,
    /// Select global numbers or inclusive ranges, e.g. 1,3-5. Ranges include interludes.
    #[arg(long, group = "selection", value_name = "LIST")]
    chapters: Option<novel::compiler::Ranges>,
    /// Select a registered part directory relative to the project. Repeat to combine.
    #[arg(long, group = "selection", value_name = "PATH")]
    part: Vec<String>,
    /// Select a registered chapter directory relative to the project. Repeat to combine.
    #[arg(long, group = "selection", value_name = "PATH")]
    chapter: Vec<String>,
    /// Select a registered scene file relative to the project. Repeat to combine.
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
