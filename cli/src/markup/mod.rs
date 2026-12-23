//! Schema 1 manuscript syntax. All offsets refer to the unmodified scene bytes.
mod lexer;
mod parser;
use crate::{Diagnostic, Related, Severity, SourceSpan};
pub use parser::parse;

#[derive(Debug)]
pub struct Scene {
    pub path: String,
    pub line_starts: Vec<usize>,
    pub blocks: Vec<Block>,
}

#[derive(Debug)]
pub struct Block {
    pub span: SourceSpan,
    pub kind: BlockKind,
}

#[derive(Debug)]
pub enum BlockKind {
    Paragraph(Vec<Inline>),
    Styled { name: String, children: Vec<Block> },
    Image(Image),
    PageBreak,
}

#[derive(Debug)]
pub struct Inline {
    pub span: SourceSpan,
    pub kind: InlineKind,
}

#[derive(Debug)]
pub enum InlineKind {
    Text { text: String, protected: bool },
    Styled { name: String, children: Vec<Inline> },
    HardLineBreak,
}

#[derive(Debug, Clone, PartialEq)]
pub struct Image {
    pub src: String,
    pub alt: String,
    pub layout: Layout,
}

#[derive(Debug, Clone, PartialEq)]
pub enum Layout {
    /// Exact percentage including the % suffix.
    Inline {
        width: String,
        caption: Option<String>,
    },
    FullPage {
        crop: Crop,
    },
    FullPageFit {
        width: String,
    },
}
impl Layout {
    pub fn is_plate(&self) -> bool {
        matches!(self, Self::FullPage { .. } | Self::FullPageFit { .. })
    }
}

#[derive(Debug, Clone, PartialEq)]
pub enum Crop {
    Center,
    Top,
    Bottom,
    Left,
    Right,
}

#[derive(Debug, Default)]
pub struct Parsed {
    /// Absent on any syntax error. Never expose a partially repaired scene.
    pub scene: Option<Scene>,
    pub diagnostics: Vec<Diagnostic>,
}

type Result<T> = std::result::Result<T, Box<Diagnostic>>;

fn diagnostic(
    path: &str,
    code: &'static str,
    span: SourceSpan,
    message: impl Into<String>,
) -> Box<Diagnostic> {
    Box::new(Diagnostic {
        file: Some(path.into()),
        span: Some(span),
        code,
        message: message.into(),
        severity: if code.starts_with('W') {
            Severity::Warning
        } else {
            Severity::Error
        },
        related: vec![],
    })
}

fn mismatch(path: &str, span: SourceSpan, opening: Option<(&str, SourceSpan)>) -> Box<Diagnostic> {
    let mut d = diagnostic(path, "E0204", span, "unexpected closing tag");
    if let Some((name, at)) = opening {
        d.message = format!("expected [/{name}] before this closing tag");
        d.related.push(Related {
            file: path.into(),
            span: at,
            message: format!("[{name}] opened here"),
        });
    }
    d
}

fn through(mut first: SourceSpan, last: SourceSpan) -> SourceSpan {
    first.end_byte = last.end_byte;
    first.end_line = last.end_line;
    first.end_column = last.end_column;
    first
}
