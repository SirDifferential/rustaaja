use crate::{
    SourceSpan,
    markup::{self, BlockKind, InlineKind, Layout},
    project::profile::{Profile, Style, Typography},
};
use std::{collections::BTreeSet, rc::Rc};

/// The parent chain retains the source nesting and relative size contexts.
#[derive(Debug)]
pub struct Context {
    pub tag: Option<(String, SourceSpan)>,
    pub parent: Option<Rc<Context>>,
    pub style: Style,
}

#[derive(Debug)]
pub struct Block {
    pub span: SourceSpan,
    pub context: Rc<Context>,
    pub content: Content,
    /// One boundary even when explicit breaks and full-page art coincide.
    pub break_before: bool,
    pub explicit_breaks: Vec<(String, SourceSpan)>,
}

#[derive(Debug)]
pub enum Content {
    Paragraph(Vec<Run>),
    Image(ResolvedImage),
}

impl Content {
    pub(crate) fn is_plate(&self) -> bool {
        matches!(self, Self::Image(img) if img.layout.is_plate())
    }

    pub(crate) fn is_fitted_plate(&self) -> bool {
        matches!(self, Self::Image(img) if matches!(img.layout, Layout::FullPageFit { .. }))
    }
}

#[derive(Debug)]
pub struct ResolvedImage {
    pub src: String,
    pub original: Option<String>,
    pub alt: String,
    pub layout: Layout,
}

#[derive(Debug)]
pub struct Run {
    pub span: SourceSpan,
    pub context: Rc<Context>,
    pub text: String,
    pub origin: Origin,
}

#[derive(Debug, PartialEq, Eq, Clone, Copy)]
pub enum Origin {
    Literal,
    Protected,
    HardLineBreak,
    EmDash,
    Ellipsis,
}

fn transform(
    text: &str,
    protected: bool,
    span: SourceSpan,
    t: &Typography,
    mut emit: impl FnMut(&str, SourceSpan, Origin),
) {
    if protected {
        return emit(text, span, Origin::Protected);
    }
    let dash = t.em_dashes == Some(true);
    let dots = t.ellipses == Some(true);
    if !(dash && text.contains("--") || dots && text.contains("...")) {
        return emit(text, span, Origin::Literal);
    }
    // Only verbatim single-line lexer runs can contain transform tokens.
    let mut at = span;
    let mut rest = text;
    while !rest.is_empty() {
        let (source, output, origin) = if dash && rest.starts_with("--") {
            (2, "—", Origin::EmDash)
        } else if dots && rest.starts_with("...") {
            (3, "…", Origin::Ellipsis)
        } else {
            let len = rest
                .char_indices()
                .skip(1)
                .find(|&(i, _)| {
                    dash && rest[i..].starts_with("--") || dots && rest[i..].starts_with("...")
                })
                .map_or(rest.len(), |(i, _)| i);
            (len, &rest[..len], Origin::Literal)
        };
        at.end_byte = at.start_byte + source;
        at.end_column = at.start_column + rest[..source].chars().count();
        emit(output, at, origin);
        at.start_byte = at.end_byte;
        at.start_column = at.end_column;
        rest = &rest[source..];
    }
}

/// A flow spans the selected scenes of one chapter or the dedication.
#[derive(Default)]
pub(super) struct Flow {
    pending: Vec<(String, SourceSpan)>,
    after_art: bool,
    started: bool,
}

pub(super) struct Resolver<'a> {
    pub profile: &'a Profile,
    pub assets: BTreeSet<String>,
    pub root: Rc<Context>,
}

impl<'a> Resolver<'a> {
    pub fn new(profile: &'a Profile) -> Self {
        let body = &profile.body;
        let style = Style {
            font: body.font.clone(),
            font_size: body.font_size.clone(),
            paragraph_indent: body.paragraph_indent.clone(),
            line_height: body.line_height.clone(),
            spacing_after: body.spacing_after.clone(),
            ..Style::default()
        };
        let mut resolver = Self {
            profile,
            assets: BTreeSet::new(),
            root: Rc::new(Context {
                parent: None,
                tag: None,
                style,
            }),
        };
        if let Some(key) = &body.font {
            resolver.assets.insert(profile.fonts[key].file.clone());
        }
        resolver
    }
    fn child(&self, parent: &Rc<Context>, name: &str, span: SourceSpan) -> Rc<Context> {
        Rc::new(Context {
            tag: Some((name.into(), span)),
            parent: Some(parent.clone()),
            style: parent.style.overlay(&self.profile.styles[name]),
        })
    }

    fn inline(&mut self, items: &[markup::Inline], ctx: &Rc<Context>, runs: &mut Vec<Run>) {
        for item in items {
            let span = item.span;
            match &item.kind {
                InlineKind::Styled { name, children } => {
                    self.inline(children, &self.child(ctx, name, span), runs)
                }
                InlineKind::HardLineBreak => runs.push(Run {
                    span,
                    context: ctx.clone(),
                    text: "\n".into(),
                    origin: Origin::HardLineBreak,
                }),
                InlineKind::Text { text, protected } => {
                    if let Some(key) = &ctx.style.font {
                        let font = &self.profile.fonts[key];
                        // Print face coverage has already been checked on the full book.
                        self.assets
                            .insert(font.face(&ctx.style).unwrap_or(&font.file).into());
                    }
                    transform(
                        text,
                        *protected,
                        span,
                        &self.profile.typography,
                        |s, span, origin| {
                            runs.push(Run {
                                span,
                                context: ctx.clone(),
                                text: s.into(),
                                origin,
                            })
                        },
                    );
                }
            }
        }
    }

    pub fn scene(&mut self, scene: &markup::Scene, flow: &mut Flow) -> Vec<Block> {
        let mut out = vec![];
        self.blocks(
            &scene.path,
            &scene.blocks,
            &self.root.clone(),
            flow,
            &mut out,
        );
        out
    }

    fn blocks(
        &mut self,
        path: &str,
        items: &[markup::Block],
        ctx: &Rc<Context>,
        flow: &mut Flow,
        out: &mut Vec<Block>,
    ) {
        for item in items {
            let span = item.span;
            let content = match &item.kind {
                BlockKind::Styled { name, children } => {
                    self.blocks(path, children, &self.child(ctx, name, span), flow, out);
                    continue;
                }
                BlockKind::PageBreak => {
                    flow.pending.push((path.to_owned(), span));
                    continue;
                }
                BlockKind::Paragraph(nodes) => {
                    let mut runs = vec![];
                    self.inline(nodes, ctx, &mut runs);
                    Content::Paragraph(runs)
                }
                BlockKind::Image(img) => {
                    let replacement = self.profile.image_overrides.get(&img.src);
                    let src = replacement.unwrap_or(&img.src);
                    self.assets.insert(src.clone());
                    Content::Image(ResolvedImage {
                        src: src.clone(),
                        original: replacement.map(|_| img.src.clone()),
                        alt: img.alt.clone(),
                        layout: img.layout.clone(),
                    })
                }
            };
            let art = content.is_plate();
            let break_before = art || flow.after_art || flow.started && !flow.pending.is_empty();
            out.push(Block {
                span,
                context: ctx.clone(),
                content,
                break_before,
                explicit_breaks: std::mem::take(&mut flow.pending),
            });
            flow.started = true;
            flow.after_art = art;
        }
    }
}
