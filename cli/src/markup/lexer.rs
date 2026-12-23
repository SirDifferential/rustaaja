use super::{BlockKind, Crop, Image, Layout, Result, diagnostic};
use crate::{
    SourceSpan,
    project::profile::{Kind, Registry, Whitespace, valid_name},
};
use std::collections::BTreeMap;

pub(super) struct Token<'a> {
    pub span: SourceSpan,
    pub kind: Lexeme<'a>,
}

pub(super) enum Lexeme<'a> {
    Text(&'a str, bool),
    Space,
    Newline,
    Open(&'a str, Kind, Whitespace),
    Close(&'a str, Kind),
    Directive(Box<BlockKind>),
}

impl Lexeme<'_> {
    pub fn structural(&self) -> bool {
        matches!(
            self,
            Self::Open(_, Kind::Block, _) | Self::Close(_, Kind::Block) | Self::Directive(_)
        )
    }
}

pub(super) struct Lexer<'a> {
    path: &'a str,
    input: &'a str,
    registry: &'a Registry,
    pub lines: Vec<usize>,
    offset: usize,
    column: usize,
}

impl<'a> Lexer<'a> {
    pub fn new(path: &'a str, input: &'a str, registry: &'a Registry) -> Self {
        Self {
            path,
            input,
            registry,
            lines: vec![0],
            offset: 0,
            column: 1,
        }
    }
    pub fn position(&self) -> SourceSpan {
        SourceSpan {
            start_byte: self.offset,
            end_byte: self.offset,
            start_line: self.lines.len(),
            end_line: self.lines.len(),
            start_column: self.column,
            end_column: self.column,
        }
    }
    fn rest(&self) -> &'a str {
        &self.input[self.offset..]
    }
    fn peek(&self) -> Option<char> {
        self.rest().chars().next()
    }
    fn advance(&mut self) -> Option<char> {
        let c = self.peek()?;
        self.offset += c.len_utf8();
        if c == '\n' {
            self.lines.push(self.offset);
            self.column = 1;
        } else {
            self.column += 1;
        }
        Some(c)
    }
    fn take(&mut self, s: &str) -> bool {
        if !self.rest().starts_with(s) {
            return false;
        }
        for _ in s.chars() {
            self.advance();
        }
        true
    }
    fn name(&mut self) -> &'a str {
        let start = self.offset;
        while matches!(self.peek(), Some('a'..='z' | '0'..='9' | '-' | '_')) {
            self.advance();
        }
        &self.input[start..self.offset]
    }

    pub fn next(&mut self) -> Result<Option<Token<'a>>> {
        let Some(c) = self.peek() else {
            return Ok(None);
        };
        let start = self.position();
        self.advance();
        let kind = match c {
            '\r' | '\n' => {
                if c == '\r' {
                    self.advance();
                }
                Lexeme::Newline
            }
            ' ' | '\t' => {
                while matches!(self.peek(), Some(' ' | '\t')) {
                    self.advance();
                }
                Lexeme::Space
            }
            '[' => self.tag().map_err(|(code, message)| {
                diagnostic(
                    self.path,
                    code,
                    super::through(start, self.position()),
                    message,
                )
            })?,
            ']' => {
                return Err(diagnostic(
                    self.path,
                    "E0205",
                    super::through(start, self.position()),
                    "escape a literal closing bracket",
                ));
            }
            '\\' => {
                let Some(escaped) = ["...", "--", "[", "]", "\\", "\"", "'"]
                    .into_iter()
                    .find(|s| self.take(s))
                else {
                    self.advance();
                    return Err(diagnostic(
                        self.path,
                        "E0205",
                        super::through(start, self.position()),
                        "invalid escape",
                    ));
                };
                Lexeme::Text(escaped, true)
            }
            _ => {
                // Keep ordinary space-separated prose in one borrowed slice.
                loop {
                    match self.peek() {
                        None | Some('[' | ']' | '\\' | '\t' | '\r' | '\n') => break,
                        Some(' ')
                            if matches!(
                                self.rest().as_bytes().get(1),
                                None | Some(b' ' | b'\t' | b'\r' | b'\n' | b'[' | b']' | b'\\')
                            ) =>
                        {
                            break;
                        }
                        _ => {
                            self.advance();
                        }
                    }
                }
                Lexeme::Text(&self.input[start.start_byte..self.offset], false)
            }
        };
        Ok(Some(Token {
            kind,
            span: super::through(start, self.position()),
        }))
    }

    fn tag(&mut self) -> std::result::Result<Lexeme<'a>, (&'static str, String)> {
        let bad = |msg: &str| ("E0205", msg.to_string());
        let close = self.take("/");
        let name = self.name();
        if !valid_name(name) {
            return Err(bad("expected a lowercase tag name"));
        }
        if matches!(name, "image" | "pagebreak") {
            if close {
                return Err(bad("directives cannot have closing tags"));
            }
            let mut attrs = BTreeMap::new();
            loop {
                let before = self.offset;
                while matches!(self.peek(), Some(' ' | '\t' | '\r' | '\n')) {
                    self.advance();
                }
                if self.take("/]") {
                    break;
                }
                if before == self.offset {
                    return Err(bad("expected whitespace or /] in directive"));
                }
                let key = self.name();
                if !valid_name(key) || !self.take("=\"") {
                    return Err(bad("expected a quoted attribute"));
                }
                let mut value = String::new();
                loop {
                    match self.advance() {
                        Some('"') => break,
                        Some('\\') => match self.advance() {
                            Some(c @ ('"' | '\\')) => value.push(c),
                            _ => return Err(bad("invalid attribute escape")),
                        },
                        Some(c) if !c.is_control() => value.push(c),
                        _ => return Err(bad("invalid or unterminated attribute value")),
                    }
                }
                if attrs.insert(key, value).is_some() {
                    return Err(bad("duplicate attribute"));
                }
                if !matches!(key, "src" | "alt" | "layout" | "crop" | "width" | "caption") {
                    return Err(bad("unknown directive attribute"));
                }
            }
            return directive(name, attrs)
                .map(Box::new)
                .map(Lexeme::Directive)
                .map_err(bad);
        }
        let Some(tag) = self.registry.tags.get(name) else {
            self.take("]");
            return Err(("E0202", format!("unknown tag [{name}]")));
        };
        if !self.take("]") {
            return Err(bad("style tags cannot have attributes or self-close"));
        }
        Ok(if close {
            Lexeme::Close(name, tag.kind)
        } else {
            Lexeme::Open(
                name,
                tag.kind,
                tag.whitespace.unwrap_or(Whitespace::Collapse),
            )
        })
    }
}

fn directive(
    name: &str,
    mut attrs: BTreeMap<&str, String>,
) -> std::result::Result<BlockKind, &'static str> {
    if name == "pagebreak" {
        return if attrs.is_empty() {
            Ok(BlockKind::PageBreak)
        } else {
            Err("pagebreak takes no attributes")
        };
    }
    let src = attrs.remove("src").ok_or("image requires src")?;
    let alt = attrs.remove("alt").ok_or("image requires alt")?;
    if !src.starts_with("assets/images/")
        || src
            .split('/')
            .any(|p| matches!(p, "" | "." | "..") || p.contains('\\'))
    {
        return Err("image src must be a relative path under assets/images/");
    }
    let layout = match attrs.remove("layout").as_deref().unwrap_or("inline") {
        mode @ ("inline" | "fullpage-fit") => {
            let width = attrs.remove("width").unwrap_or_else(|| "100%".into());
            if !crate::project::profile::valid_image_width(&width) {
                return Err("image width must be 1% through 100%");
            }
            if mode == "fullpage-fit" {
                Layout::FullPageFit { width }
            } else {
                Layout::Inline {
                    width,
                    caption: attrs.remove("caption"),
                }
            }
        }
        "fullpage" => {
            let crop = match attrs.remove("crop").as_deref().unwrap_or("center") {
                "center" => Crop::Center,
                "top" => Crop::Top,
                "bottom" => Crop::Bottom,
                "left" => Crop::Left,
                "right" => Crop::Right,
                _ => return Err("invalid full-page crop anchor"),
            };
            Layout::FullPage { crop }
        }
        _ => return Err("invalid image layout"),
    };
    if !attrs.is_empty() {
        return Err("unknown or incompatible image attribute");
    }
    Ok(BlockKind::Image(Image { src, alt, layout }))
}
