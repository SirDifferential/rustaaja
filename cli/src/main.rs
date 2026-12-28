mod args;
mod diagnostics;
mod output;

use args::{Cli, Command, Format, Target};
use clap::{CommandFactory, Parser, ValueEnum, error::ErrorKind};
use novel::{Diagnostic, Severity, Status};
use output::Sink;
use std::{
    env,
    ffi::OsString,
    io::{self, Write},
    process::ExitCode,
};

// Recover routing information even when clap rejects an argument.
#[derive(Default)]
struct Route {
    json: bool,
    command: Option<String>,
    target: Option<String>,
}

impl Route {
    fn scan(args: &[OsString]) -> Self {
        let mut route = Self::default();
        let spec = Cli::command();
        // An unknown command still consumes the command position.
        let mut command_pending = true;
        let mut iter = args.iter().peekable();
        while let Some(arg) = iter.next() {
            let arg = arg.to_string_lossy();
            match arg.as_ref() {
                "--" => break,
                "--format" => {
                    if iter.next().is_some_and(|s| s == "ndjson") {
                        route.json = true;
                    }
                }
                "--format=ndjson" => route.json = true,
                "--project" if command_pending => {
                    iter.next_if(|s| !s.to_string_lossy().starts_with('-'));
                }
                flag if flag.starts_with('-') => {}
                name if command_pending => {
                    command_pending = false;
                    if spec.find_subcommand(name).is_some() {
                        route.command = Some(name.to_owned());
                    }
                }
                name if route.command.as_deref() == Some("build") && route.target.is_none() => {
                    if Target::from_str(name, false).is_ok() {
                        route.target = Some(name.to_owned());
                    }
                }
                _ => {}
            }
        }
        route
    }
}

fn run() -> io::Result<Status> {
    let argv: Vec<_> = env::args_os().collect();
    if argv.len() == 2 && argv[1] == "--test-crash" {
        panic!("Intentional CLI diagnostics test");
    }
    let mut route = Route::scan(&argv[1..]);
    let parsed = Cli::try_parse_from(&argv);
    let mut project = String::from(".");
    match &parsed {
        Err(err)
            if matches!(
                err.kind(),
                ErrorKind::DisplayHelp | ErrorKind::DisplayVersion
            ) =>
        {
            write!(io::stdout().lock(), "{err}")?;
            return Ok(Status::Success);
        }
        Ok(cli) => {
            route.json = cli.format == Format::Ndjson;
            project = cli.project.display().to_string();
            match &cli.command {
                Command::Init { directory } => project = directory.display().to_string(),
                Command::Build(build) => {
                    route.target = build
                        .target
                        .to_possible_value()
                        .map(|t| t.get_name().to_owned())
                }
                _ => {}
            }
        }
        _ => {}
    }
    if let Ok(Cli {
        command: Command::Proofread(options),
        project,
        format: Format::Human,
    }) = &parsed
    {
        return Ok(novel::proofread::run(project, options));
    }
    let mut sink = Sink::start(
        io::stdout().lock(),
        io::stderr().lock(),
        route.json,
        route.command.clone(),
        &project,
        route.target.as_deref(),
    )?;
    let (status, code, message) = match parsed {
        Err(err) => (
            Status::Arguments,
            "E0401",
            err.to_string().trim_end().to_owned(),
        ),
        Ok(cli) => match cli.command {
            Command::Init { directory } => {
                if let Err(d) = novel::project::init(&directory) {
                    sink.report(&d)?;
                    return sink.finish(Status::Environment, false);
                }
                sink.initialized(&project)?;
                return sink.finish(Status::Success, false);
            }
            Command::Tree => return sink.inspect(&cli.project, true, false, None, false, None),
            Command::Validate {
                strict,
                export_profile,
                all_export_profiles,
            } => {
                return sink.inspect(
                    &cli.project,
                    false,
                    strict,
                    export_profile,
                    all_export_profiles,
                    None,
                );
            }
            Command::Build(b) if b.target == Target::All && b.export_profile.is_some() => (
                Status::Arguments,
                "E0401",
                "build all cannot use --export-profile".to_owned(),
            ),
            Command::Stats {
                by_chapter,
                by_scene,
            } => {
                use novel::compiler::stats::Detail;
                let detail = if by_chapter {
                    Detail::Chapter
                } else if by_scene {
                    Detail::Scene
                } else {
                    Detail::Summary
                };
                return sink.inspect(&cli.project, false, false, None, false, Some(detail));
            }
            Command::Build(b) => return sink.preflight(&cli.project, b),
            Command::Proofread(_) => (
                Status::Arguments,
                "E0401",
                "Use proofread --json instead of NDJSON".into(),
            ),
            Command::Clean => return sink.clean(&cli.project),
        },
    };
    sink.report(&Diagnostic {
        severity: Severity::Error,
        code,
        message,
        file: None,
        span: None,
        related: vec![],
    })?;
    sink.finish(status, false)
}

fn main() -> ExitCode {
    diagnostics::supervise(execute)
}

fn execute() -> ExitCode {
    match run() {
        Ok(status) => ExitCode::from(status as u8),
        Err(err) => {
            let _ = writeln!(io::stderr(), "E0601: cannot write command output: {err}");
            ExitCode::from(Status::Environment as u8)
        }
    }
}
