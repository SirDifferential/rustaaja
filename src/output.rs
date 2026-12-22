use novel::{Counts, Diagnostic, Status};
use serde_json::{Value, json};
use std::io::{self, Write};

fn diagnostic_status(d: &Diagnostic) -> Status {
    match d.code {
        "E0601" | "E0602" | "E0603" => Status::Environment,
        "E0501" | "E0502" => Status::Export,
        "E0401" => Status::Arguments,
        "E0901" => Status::Internal,
        _ => Status::Validation,
    }
}

pub struct Sink<W, E> {
    output: W,
    errors: E,
    json: bool,
    command: Option<String>,
    seq: u64,
    counts: Counts,
}

impl<W: Write, E: Write> Sink<W, E> {
    pub fn start(
        output: W,
        errors: E,
        json: bool,
        command: Option<String>,
        project: &str,
        target: Option<&str>,
    ) -> io::Result<Self> {
        let mut sink = Self {
            output,
            errors,
            json,
            command,
            seq: 0,
            counts: Counts::default(),
        };
        sink.emit(
            "operation_started",
            json!({"project":project,"target":target}),
        )?;
        Ok(sink)
    }

    fn emit(&mut self, event: &str, mut fields: Value) -> io::Result<()> {
        if self.json {
            self.seq += 1;
            fields["v"] = json!(1);
            fields["event"] = json!(event);
            fields["command"] = json!(self.command);
            fields["seq"] = json!(self.seq);
            serde_json::to_writer(&mut self.output, &fields)?;
            writeln!(self.output)?;
            self.output.flush()?;
        }
        Ok(())
    }

    pub fn inspect(
        mut self,
        path: &std::path::Path,
        tree: bool,
        strict: bool,
        profile: Option<String>,
        all: bool,
        stats: Option<novel::compiler::stats::Detail>,
    ) -> io::Result<Status> {
        self.emit("phase_started", json!({"phase":"load"}))?;
        let project = match novel::project::Project::load(path) {
            Ok(p) => p,
            Err(d) => return self.failed_phase("load", &d),
        };
        self.emit("phase_finished", json!({"phase":"load","success":true}))?;
        let mut status = Status::Success;
        let parsed = if tree {
            None
        } else {
            self.emit("phase_started", json!({"phase":"parse"}))?;
            let result = match project.parse_manuscript() {
                Ok(r) => r,
                Err(d) => return self.failed_phase("parse", &d),
            };
            for d in &result.diagnostics {
                if d.code == "E0601" {
                    status = Status::Environment;
                }
                self.report(d)?;
            }
            let success = self.counts.outcome(status, strict) == Status::Success;
            self.emit("phase_finished", json!({"phase":"parse","success":success}))?;
            Some(result)
        };
        self.emit("phase_started", json!({"phase":"validate"}))?;
        let (inv, book) = match parsed {
            Some(r) => (r.inventory, r.manuscript),
            None => match project.inventory(false) {
                Ok(inv) => (inv, None),
                Err(d) => return self.failed_phase("validate", &d),
            },
        };
        if tree {
            for node in &inv.nodes {
                if self.json {
                    self.emit("tree_node", serde_json::to_value(node)?)?;
                } else {
                    let indent = match node.kind {
                        "chapter" => "  ",
                        "scene" if node.path.starts_with("manuscript/") => "    ",
                        "scene" => "  ",
                        _ => "",
                    };
                    let state = if !node.enabled {
                        " (disabled)"
                    } else if !node.effective_enabled {
                        " (disabled by ancestor)"
                    } else {
                        ""
                    };
                    writeln!(
                        self.output,
                        "{indent}{}{state}  [{}]",
                        node.label, node.path
                    )?;
                }
            }
        }
        self.inventory_info(&inv)?;
        let names = if all {
            match project.profile_names() {
                Ok(names) => names,
                Err(d) => return self.failed_phase("validate", &d),
            }
        } else {
            profile.into_iter().collect()
        };
        for name in &names {
            let diagnostics = match project.checked_profile(&inv, book.as_ref(), name) {
                Ok((_, warnings)) => warnings,
                Err(errors) => errors,
            };
            for d in diagnostics {
                if d.code == "E0601" {
                    status = Status::Environment;
                }
                self.report(&d)?;
            }
        }
        let scenes = inv.nodes.iter().filter(|n| n.kind == "scene").count();
        let chapters = inv.nodes.iter().filter(|n| n.kind == "chapter").count();
        let parts = project.structure.parts.len();
        let backmatter = project.structure.backmatter.len();
        let excluded = inv.excluded.len();
        let profiles = names.len();
        let success = self.counts.outcome(status, strict) == Status::Success;
        self.emit("phase_finished",json!({"phase":"validate","success":success,"scope":"structure",
            "parts":parts,"chapters":chapters,"backmatter":backmatter,"scenes":scenes,"excluded":excluded,"profiles":profiles}))?;
        if let Some(detail) = stats {
            if let Some(book) = book.filter(|_| success) {
                for row in novel::compiler::stats::rows(&inv, &book, detail) {
                    if self.json {
                        self.emit("stats_row", serde_json::to_value(&row)?)?;
                    } else {
                        writeln!(
                            self.output,
                            "{:>8}  {}  {}",
                            row.words,
                            row.kind,
                            row.path.unwrap_or("")
                        )?;
                    }
                }
            }
        } else if !self.json && !tree {
            writeln!(
                self.output,
                "Structure and scene markup checks\nParts: {parts}  Chapters: {chapters}  Back matter: {backmatter}  Scenes: {scenes}  Excluded: {excluded}  Profiles: {profiles}"
            )?;
        }
        self.finish(status, strict)
    }

    fn inventory_info(&mut self, inv: &novel::project::Inventory) -> io::Result<()> {
        for node in inv.nodes.iter().filter(|n| !n.enabled) {
            self.report(&Diagnostic {
                severity: novel::Severity::Info,
                code: "I0102",
                file: Some(node.path.clone()),
                span: None,
                message: format!("disabled {}", node.kind),
                related: vec![],
            })?;
        }
        for item in &inv.excluded {
            self.emit("excluded", serde_json::to_value(item)?)?;
            self.report(&Diagnostic {
                severity: novel::Severity::Info,
                code: "I0101",
                file: Some(item.path.clone()),
                span: None,
                message: format!("excluded {}", item.kind),
                related: vec![],
            })?;
        }
        Ok(())
    }

    pub fn preflight(
        mut self,
        path: &std::path::Path,
        b: crate::args::Build,
    ) -> io::Result<Status> {
        use crate::args::Target;
        use novel::project::profile::Target as Profile;
        self.emit("phase_started", json!({"phase":"load"}))?;
        let project = match novel::project::Project::load(path) {
            Ok(p) => p,
            Err(d) => return self.failed_phase("load", &d),
        };
        self.emit("phase_finished", json!({"phase":"load","success":true}))?;
        self.emit("phase_started", json!({"phase":"parse"}))?;
        let source = match novel::compiler::Source::read(&project) {
            Ok(s) => s,
            Err(errors) => return self.errors("parse", errors),
        };
        for d in &source.warnings {
            self.report(d)?;
        }
        self.inventory_info(source.inventory())?;
        self.emit("phase_finished", json!({"phase":"parse","success":true}))?;
        let targets = &[
            ("epub", Profile::Epub),
            ("odt", Profile::Odt),
            ("paperback", Profile::Pdf),
        ];
        let chosen = match b.target {
            Target::All => &targets[..],
            Target::Epub => &targets[..1],
            Target::Odt => &targets[1..2],
            Target::Pdf => &targets[2..],
        };
        let mut resolved = Vec::new();
        let strict = b.strict;
        let name = b.export_profile.clone();
        let selection = b.selection();
        self.emit("phase_started", json!({"phase":"resolve"}))?;
        for (default, target) in chosen {
            let profile = name.as_deref().unwrap_or(default);
            match source.compile(profile, &selection) {
                Err(errors) => return self.errors("resolve", errors),
                Ok(doc) if doc.profile.target != *target => {
                    return self.failed_phase(
                        "resolve",
                        &Diagnostic {
                            code: "E0302",
                            severity: novel::Severity::Error,
                            file: Some(format!("export-profiles/{profile}.toml")),
                            span: None,
                            related: vec![],
                            message: "profile target does not match build target".into(),
                        },
                    );
                }
                Ok(doc) => {
                    for d in &doc.warnings {
                        self.report(d)?;
                    }
                    resolved.push((profile, doc));
                }
            }
        }
        let status = self.counts.outcome(Status::Success, strict);
        self.emit(
            "phase_finished",
            json!({"phase":"resolve","success":status==Status::Success}),
        )?;
        if status != Status::Success {
            return self.finish(status, strict);
        }
        let mut outputs = Vec::new();
        let mut batch: Option<novel::stage::Stage> = None;
        for (profile, doc) in resolved {
            let target = match doc.profile.target {
                Profile::Epub => "epub",
                Profile::Odt => "odt",
                Profile::Pdf => "pdf",
            };
            let phase = format!("export_{target}");
            self.emit("phase_started", json!({"phase":phase}))?;
            let stage = match &mut batch {
                Some(stage) => {
                    if let Err(d) = stage.add(profile, &doc) {
                        return self.failed_phase(&phase, &d);
                    }
                    stage
                }
                None => match novel::stage::Stage::create(&project, profile, &doc) {
                    Ok(stage) => batch.insert(stage),
                    Err(d) => return self.failed_phase(&phase, &d),
                },
            };
            for d in stage.warnings.drain(..) {
                self.report(&d)?
            }
            outputs.push((target, profile, doc.partial));
            self.emit("phase_finished", json!({"phase":phase,"success":true}))?;
        }
        let mut stage = batch.expect("every build target selects at least one profile");
        self.emit("phase_started", json!({"phase":"verify"}))?;
        let check = stage.verify();
        for d in &stage.warnings {
            self.report(d)?
        }
        if let Err(d) = check {
            return self.failed_phase("verify", &d);
        }
        let status = self.counts.outcome(Status::Success, strict);
        self.emit(
            "phase_finished",
            json!({"phase":"verify","success":status==Status::Success}),
        )?;
        if status != Status::Success {
            return self.finish(status, strict);
        }
        self.emit("phase_started", json!({"phase":"publish"}))?;
        let mut paths = Vec::new();
        let result = stage.publish(&mut paths);
        self.emit(
            "phase_finished",
            json!({"phase":"publish","success":result.is_ok()}),
        )?;
        for (path, (target, profile, partial)) in paths.iter().zip(outputs) {
            self.emit(
                "artifact",
                json!({"path":path,"target":target,"export_profile":profile,"partial":partial}),
            )?;
            if !self.json {
                writeln!(self.output, "Published {path}")?;
            }
        }
        if let Err(d) = result {
            self.report(&d)?;
            return self.finish(diagnostic_status(&d), strict);
        }
        self.finish(Status::Success, strict)
    }

    pub fn clean(mut self, path: &std::path::Path) -> io::Result<Status> {
        self.emit("phase_started", json!({"phase":"clean"}))?;
        let mut removed = Vec::new();
        let result = novel::stage::clean(path, &mut removed);
        for path in removed {
            self.emit("removed", json!({"path":path}))?;
            if !self.json {
                writeln!(self.output, "Removed {path}")?;
            }
        }
        if let Err(d) = result {
            return self.failed_phase("clean", &d);
        }
        self.emit("phase_finished", json!({"phase":"clean","success":true}))?;
        self.finish(Status::Success, false)
    }

    fn errors(mut self, phase: &str, errors: Vec<Diagnostic>) -> io::Result<Status> {
        let mut status = Status::Validation;
        for d in errors {
            match d.code {
                "E0601" => status = Status::Environment,
                "E0401" => status = Status::Arguments,
                _ => {}
            }
            self.report(&d)?;
        }
        self.emit("phase_finished", json!({"phase":phase,"success":false}))?;
        self.finish(status, false)
    }

    fn failed_phase(mut self, phase: &str, d: &Diagnostic) -> io::Result<Status> {
        self.report(d)?;
        self.emit("phase_finished", json!({"phase":phase,"success":false}))?;
        self.finish(diagnostic_status(d), false)
    }

    pub fn initialized(&mut self, project: &str) -> io::Result<()> {
        let note = "Supply an ISBN-13 and licensed fonts in the paperback profile before print validation.";
        if self.json {
            self.emit("initialized", json!({"project":project,"message":note}))?;
        } else {
            writeln!(self.output, "Initialized {project}. {note}")?;
        }
        self.report(&Diagnostic {
            severity: novel::Severity::Warning,
            code: "W0101",
            message: "empty starter scene".into(),
            file: Some("manuscript/part-one/chapter-one/scene-one.txt".into()),
            span: None,
            related: vec![],
        })
    }

    pub fn report(&mut self, diagnostic: &Diagnostic) -> io::Result<()> {
        self.counts.record(diagnostic.severity);
        if self.json {
            return self.emit("diagnostic", serde_json::to_value(diagnostic)?);
        }
        if let Some(path) = &diagnostic.file {
            write!(self.errors, "{path}")?;
            if let Some(span) = diagnostic.span {
                write!(self.errors, ":{}:{}", span.start_line, span.start_column)?;
            }
            write!(self.errors, ": ")?;
        }
        writeln!(self.errors, "{}: {}", diagnostic.code, diagnostic.message)?;
        for r in &diagnostic.related {
            writeln!(
                self.errors,
                "  {}:{}:{}: {}",
                r.file, r.span.start_line, r.span.start_column, r.message
            )?;
        }
        Ok(())
    }

    pub fn finish(mut self, status: Status, strict: bool) -> io::Result<Status> {
        let result = self.counts.outcome(status, strict);
        self.emit("operation_finished",json!({
            "success":result==Status::Success,"exit_code":result as u8,
            "errors":self.counts.errors,"warnings":self.counts.warnings,"infos":self.counts.infos
        }))?;
        Ok(result)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use novel::{Severity, SourceSpan};

    #[test]
    fn escaped_message_span_and_strict_terminal() -> io::Result<()> {
        let mut bytes = Vec::new();
        let mut sink = Sink::start(
            &mut bytes,
            io::sink(),
            true,
            Some("validate".into()),
            ".",
            None,
        )?;
        let d = Diagnostic {
            severity: Severity::Warning,
            code: "W0201",
            message: "line\n\"two\"".into(),
            file: Some("scene.txt".into()),
            span: Some(SourceSpan {
                start_byte: 0,
                end_byte: 4,
                start_line: 1,
                start_column: 1,
                end_line: 1,
                end_column: 2,
            }),
            related: vec![],
        };
        sink.report(&d)?;
        assert_eq!(sink.finish(Status::Success, true)?, Status::Validation);
        let text = String::from_utf8(bytes).unwrap();
        let rows: Vec<Value> = text
            .lines()
            .map(|s| serde_json::from_str(s).unwrap())
            .collect();
        assert_eq!(rows.len(), 3);
        assert_eq!(rows[1]["message"], d.message);
        assert_eq!(rows[1]["span"]["end_byte"], 4);
        assert_eq!(rows[1]["severity"], "warning");
        assert_eq!(rows[2]["errors"], 0);
        assert_eq!(rows[2]["warnings"], 1);
        assert_eq!(rows[2]["exit_code"], 1);
        Ok(())
    }
}
