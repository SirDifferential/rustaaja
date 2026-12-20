use novel::{Counts, Diagnostic, Status};
use serde_json::{Value, json};
use std::io::{self, Write};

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
            Some(result.inventory)
        };
        self.emit("phase_started", json!({"phase":"validate"}))?;
        let inv = match parsed {
            Some(inv) => inv,
            None => match project.inventory(false) {
                Ok(inv) => inv,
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
                    writeln!(self.output, "{indent}{}  [{}]", node.label, node.path)?;
                }
            }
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
        let names = if all {
            match project.profile_names() {
                Ok(names) => names,
                Err(d) => return self.failed_phase("validate", &d),
            }
        } else {
            profile.into_iter().collect()
        };
        for d in project.check_profiles(&inv, &names) {
            if d.code == "E0601" {
                status = Status::Environment;
            }
            self.report(&d)?;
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
        if !self.json && !tree {
            writeln!(
                self.output,
                "Structure and scene markup checks\nParts: {parts}  Chapters: {chapters}  Back matter: {backmatter}  Scenes: {scenes}  Excluded: {excluded}  Profiles: {profiles}"
            )?;
        }
        self.finish(status, strict)
    }

    fn failed_phase(mut self, phase: &str, d: &Diagnostic) -> io::Result<Status> {
        self.report(d)?;
        self.emit("phase_finished", json!({"phase":phase,"success":false}))?;
        self.finish(
            if d.code == "E0601" {
                Status::Environment
            } else {
                Status::Validation
            },
            false,
        )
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
