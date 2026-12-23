use super::{
    lexer::{Lexeme, Lexer, Token},
    *,
};
use crate::project::profile::{Registry, Whitespace};

// Explicit stacks during parsing. Bound recursive ownership depth too, so a
// hostile input cannot exhaust the stack when the resulting tree is dropped.
const MAX_DEPTH: usize = 256;

pub fn parse(path: &str, bytes: &[u8], registry: &Registry) -> Parsed {
    let mut result = Parsed::default();
    match parse_inner(path, bytes, registry, &mut result.diagnostics) {
        Ok(scene) => result.scene = Some(scene),
        Err(d) => result.diagnostics.push(*d),
    }
    result
}

fn invalid(path: &str, prefix: &str, size: usize, what: &str) -> Box<Diagnostic> {
    let line = prefix.bytes().filter(|b| *b == b'\n').count() + 1;
    let col = prefix.rsplit('\n').next().unwrap_or("").chars().count() + 1;
    diagnostic(
        path,
        "E0201",
        SourceSpan {
            start_byte: prefix.len(),
            end_byte: prefix.len() + size,
            start_line: line,
            end_line: line,
            start_column: col,
            end_column: col + 1,
        },
        what,
    )
}

fn parse_inner(
    path: &str,
    bytes: &[u8],
    registry: &Registry,
    diagnostics: &mut Vec<Diagnostic>,
) -> Result<Scene> {
    let input = std::str::from_utf8(bytes).map_err(|e| {
        let valid = e.valid_up_to();
        invalid(
            path,
            std::str::from_utf8(&bytes[..valid]).unwrap_or(""),
            e.error_len().unwrap_or(bytes.len() - valid),
            "invalid UTF-8",
        )
    })?;
    if input.starts_with('\u{feff}') {
        return Err(invalid(path, "", 3, "unexpected UTF-8 BOM"));
    }
    for (i, b) in bytes.iter().enumerate() {
        if *b < 32
            && !matches!(*b, b'\t' | b'\n')
            && !(*b == b'\r' && bytes.get(i + 1) == Some(&b'\n'))
        {
            return Err(invalid(
                path,
                &input[..i],
                1,
                "forbidden control or lone carriage return",
            ));
        }
    }

    let mut lexer = Lexer::new(path, input, registry);
    let mut parser = Parser {
        path,
        diagnostics,
        blocks: vec![],
        stack: vec![],
        paragraph: vec![],
        pending: None,
    };
    let mut line = vec![];
    while let Some(token) = lexer.next()? {
        if matches!(token.kind, Lexeme::Newline) {
            parser.line(&mut line, Some(token.span))?;
        } else {
            line.push(token);
        }
    }
    parser.line(&mut line, None)?;
    parser.flush(None)?;
    if let Some(frame) = parser.stack.last() {
        return Err(diagnostic(
            path,
            "E0203",
            frame.open,
            format!("unclosed [{}]", frame.name),
        ));
    }
    if parser.blocks.is_empty() {
        parser
            .diagnostics
            .push(*diagnostic(path, "W0101", lexer.position(), "empty scene"));
    }
    Ok(Scene {
        path: path.into(),
        blocks: parser.blocks,
        line_starts: lexer.lines,
    })
}

struct Frame<'a, T> {
    name: &'a str,
    open: SourceSpan,
    outer: Vec<T>,
    mode: Whitespace,
}

struct Parser<'a, 'd> {
    path: &'a str,
    diagnostics: &'d mut Vec<Diagnostic>,
    blocks: Vec<Block>,
    stack: Vec<Frame<'a, Block>>,
    paragraph: Vec<Token<'a>>,
    pending: Option<SourceSpan>,
}

impl<'a> Parser<'a, '_> {
    fn line(&mut self, line: &mut Vec<Token<'a>>, end: Option<SourceSpan>) -> Result<()> {
        if matches!(line.last().map(|t| &t.kind), Some(Lexeme::Space)) {
            line.pop();
        }
        if matches!(line.first().map(|t| &t.kind), Some(Lexeme::Space)) {
            line.remove(0);
        }
        if line.is_empty() {
            return self.flush(self.pending);
        }
        if let Some(mark) = line.iter().find(|t| t.kind.structural()) {
            if line.len() != 1 {
                return Err(diagnostic(
                    self.path,
                    "E0205",
                    mark.span,
                    "block tags and directives require their own line",
                ));
            }
            self.flush(Some(mark.span))?;
            return self.block(line.pop().unwrap());
        }
        // Only two adjacent prose lines produce a newline token.
        if let Some(span) = self.pending.take() {
            self.paragraph.push(Token {
                kind: Lexeme::Newline,
                span,
            });
        }
        self.paragraph.append(line);
        self.pending = end;
        Ok(())
    }

    fn block(&mut self, t: Token<'a>) -> Result<()> {
        let mut span = t.span;
        let kind = match t.kind {
            Lexeme::Open(name, _, mode) => {
                if self.stack.len() >= MAX_DEPTH {
                    return Err(diagnostic(self.path, "E0205", span, "nesting too deep"));
                }
                self.stack.push(Frame {
                    name,
                    open: span,
                    mode,
                    outer: std::mem::take(&mut self.blocks),
                });
                return Ok(());
            }
            Lexeme::Close(name, _) => {
                let Some(frame) = self.stack.pop() else {
                    return Err(mismatch(self.path, span, None));
                };
                if frame.name != name {
                    return Err(mismatch(self.path, span, Some((frame.name, frame.open))));
                }
                span = through(frame.open, span);
                if self.blocks.is_empty() {
                    return Err(diagnostic(self.path, "E0205", span, "empty styled block"));
                }
                BlockKind::Styled {
                    name: name.into(),
                    children: std::mem::replace(&mut self.blocks, frame.outer),
                }
            }
            Lexeme::Directive(kind) => {
                let kind = *kind;
                if !self.stack.is_empty()
                    && matches!(
                        kind,
                        BlockKind::PageBreak
                            | BlockKind::Image(Image {
                                layout: Layout::FullPage { .. } | Layout::FullPageFit { .. },
                                ..
                            })
                    )
                {
                    return Err(diagnostic(
                        self.path,
                        "E0205",
                        span,
                        "page breaks and full-page images must be top-level",
                    ));
                }
                kind
            }
            _ => unreachable!("only structural tokens reach block"),
        };
        self.blocks.push(Block { span, kind });
        Ok(())
    }

    fn flush(&mut self, boundary: Option<SourceSpan>) -> Result<()> {
        self.pending = None;
        let Some(first) = self.paragraph.first() else {
            return Ok(());
        };
        let span = through(first.span, self.paragraph.last().unwrap().span);
        let preserve = self
            .stack
            .last()
            .is_some_and(|s| s.mode == Whitespace::PreserveLines);
        let mut children = vec![];
        let mut stack: Vec<Frame<Inline>> = vec![];
        // Markup is transparent to trimming and space collapse. Only emit a
        // space between actual text tokens, at its original style position.
        let last_text = self
            .paragraph
            .iter()
            .rposition(|t| matches!(t.kind, Lexeme::Text(..)));
        // A text token counts for every enclosing style. Compare its end with
        // each opening tag to avoid rescanning nested children after collapse.
        let mut last_non_whitespace_end = 0;
        let mut space = true;
        for (i, token) in self.paragraph.drain(..).enumerate() {
            let at = token.span;
            match token.kind {
                Lexeme::Open(name, _, mode) => {
                    if stack.len() + self.stack.len() >= MAX_DEPTH {
                        return Err(diagnostic(self.path, "E0205", at, "nesting too deep"));
                    }
                    stack.push(Frame {
                        name,
                        open: at,
                        outer: std::mem::take(&mut children),
                        mode,
                    });
                }
                Lexeme::Close(name, _) => {
                    let Some(frame) = stack.pop() else {
                        return Err(mismatch(self.path, at, None));
                    };
                    if frame.name != name {
                        return Err(mismatch(self.path, at, Some((frame.name, frame.open))));
                    }
                    let span = through(frame.open, at);
                    if frame.open.end_byte == at.start_byte {
                        return Err(diagnostic(self.path, "E0205", span, "empty inline style"));
                    }
                    if last_non_whitespace_end <= frame.open.end_byte {
                        self.diagnostics.push(*diagnostic(
                            self.path,
                            "W0202",
                            frame.open,
                            format!("[{name}] contains only whitespace"),
                        ));
                    }
                    let inner = std::mem::replace(&mut children, frame.outer);
                    if inner.is_empty() {
                        continue;
                    }
                    children.push(Inline {
                        span,
                        kind: InlineKind::Styled {
                            name: name.into(),
                            children: inner,
                        },
                    });
                }
                Lexeme::Text(text, protected) => {
                    if !stack.is_empty() && !text.trim().is_empty() {
                        last_non_whitespace_end = at.end_byte;
                    }
                    push_text(&mut children, at, text, protected);
                    space = false;
                }
                Lexeme::Newline if preserve => {
                    children.push(Inline {
                        span: at,
                        kind: InlineKind::HardLineBreak,
                    });
                    space = true;
                }
                Lexeme::Space | Lexeme::Newline => {
                    if matches!(token.kind, Lexeme::Newline) {
                        self.diagnostics.push(*diagnostic(
                            self.path,
                            "W0201",
                            at,
                            "single newline collapsed within paragraph",
                        ));
                    }
                    if !space && last_text.is_some_and(|last| last > i) {
                        push_text(&mut children, at, " ", false);
                    }
                    space = true;
                }
                Lexeme::Directive(_) => unreachable!("directives are block items"),
            }
        }
        if let Some(frame) = stack.last() {
            let mut d = diagnostic(
                self.path,
                "E0203",
                frame.open,
                format!("unclosed [{}] before paragraph or scene end", frame.name),
            );
            if let Some(span) = boundary {
                d.related.push(Related {
                    file: self.path.into(),
                    span,
                    message: "inline style cannot cross this boundary".into(),
                });
            }
            return Err(d);
        }
        if !children.is_empty() {
            self.blocks.push(Block {
                span,
                kind: BlockKind::Paragraph(children),
            });
        }
        Ok(())
    }
}

fn push_text(children: &mut Vec<Inline>, span: SourceSpan, value: &str, protected: bool) {
    if let Some(Inline {
        span: prev,
        kind: InlineKind::Text {
            text,
            protected: false,
        },
    }) = children.last_mut()
    {
        if !protected
            && prev.end_byte == span.start_byte
            && text.len() == prev.end_byte - prev.start_byte
            && value.len() == span.end_byte - span.start_byte
            && prev.start_line == span.end_line
        {
            text.push_str(value);
            *prev = through(*prev, span);
            return;
        }
    }
    children.push(Inline {
        span,
        kind: InlineKind::Text {
            text: value.into(),
            protected,
        },
    });
}
