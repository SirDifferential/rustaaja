//! Diagnostics shared by the compiler and its clients.
pub mod compiler;
pub mod epub;
pub mod markup;
pub mod odt;
mod pdf;
pub mod project;
pub mod proofread;
pub mod stage;
mod versions;
mod xml;
use serde::Serialize;

pub const SCHEMA_VERSION: u8 = 1;

#[derive(Clone, Copy, Debug, Eq, PartialEq, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum Severity {
    Info,
    Warning,
    Error,
}

/// Byte offsets are zero-based, end-exclusive. Lines and scalar columns start at one.
#[derive(Clone, Copy, Debug, Eq, PartialEq, Serialize)]
pub struct SourceSpan {
    pub start_byte: usize,
    pub end_byte: usize,
    pub start_line: usize,
    pub start_column: usize,
    pub end_line: usize,
    pub end_column: usize,
}

#[derive(Debug, Serialize)]
pub struct Related {
    pub file: String,
    pub span: SourceSpan,
    pub message: String,
}

#[derive(Debug, Serialize)]
pub struct Diagnostic {
    pub severity: Severity,
    pub code: &'static str,
    pub message: String,
    pub file: Option<String>,
    pub span: Option<SourceSpan>,
    #[serde(skip_serializing_if = "Vec::is_empty")]
    pub related: Vec<Related>,
}

#[derive(Debug, Copy, Clone, PartialEq, Eq)]
#[repr(u8)]
pub enum Status {
    Success = 0,
    Validation = 1,
    Arguments = 2,
    Export = 3,
    Environment = 4,
    Internal = 5,
    #[cfg(feature = "local-proofreading")]
    Interrupted = 130,
}

#[derive(Default)]
pub struct Counts {
    pub errors: usize,
    pub warnings: usize,
    pub infos: usize,
}

impl Counts {
    pub fn record(&mut self, severity: Severity) {
        match severity {
            Severity::Error => self.errors += 1,
            Severity::Warning => self.warnings += 1,
            Severity::Info => self.infos += 1,
        }
    }

    pub fn outcome(&self, status: Status, strict: bool) -> Status {
        if status == Status::Success && (self.errors > 0 || (strict && self.warnings > 0)) {
            Status::Validation
        } else {
            status
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn strict_preserves_severity_and_explicit_failures() {
        let mut counts = Counts::default();
        counts.record(Severity::Info);
        assert_eq!(counts.outcome(Status::Success, true), Status::Success);
        counts.record(Severity::Warning);
        assert_eq!(counts.outcome(Status::Success, false), Status::Success);
        assert_eq!(counts.outcome(Status::Success, true), Status::Validation);
        assert_eq!(counts.outcome(Status::Export, true), Status::Export);
        assert_eq!((counts.errors, counts.warnings, counts.infos), (0, 1, 1));
    }
}
