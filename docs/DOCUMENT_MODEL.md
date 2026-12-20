# Semantic model and compiler

Illustrative type signatures, not prescribed code layout:

- SourceSpan { path, start_byte, end_byte, start_line, start_column, end_line, end_column }; byte offsets zero-based half-open, line/column one-based Unicode scalars.
- Book { metadata, parts: Vec<Part>, backmatter: Vec<Chapter>, dedication: Option<Scene> }
- Part { path, title, chapters }; Chapter { path, title?, numbered, original_number?, scenes }; Scene { path, separator_after?, blocks }
- Block = Paragraph(Vec<Inline>) | StyledBlock(name, Vec<Block>) | Image(ImageSpec) | PageBreak
- Inline = Text(runs with protection/span) | StyledInline(name, children) | HardLineBreak
- ImageSpec { asset, alt, layout, width?, caption?, crop? }; every node carries source provenance.
- ResolvedDocument has selected section list, generated front matter, heading labels/anchors, separators, typed resolved style data and asset references. No exporter-specific markup. Generate deterministic XML-safe IDs from canonical paths (e.g. hash with fixed algorithm; collision check).
- TOC entries derive from resolved headings and section start anchors, not filenames. Anchor each chapter at its heading before any opening art, following DESIGN.md. Include parts (only if rendered), all chapter headings and named backmatter. Not scenes, dedication or generated front matter. PDF associates entries with actual page labels via typesetter.

## Full versus partial

Read and parse complete active project first, issue errors anywhere. Assign one monotonically increasing counter across parts, increment only numbered chapters; do not number backmatter. Form the label from headings.chapter_label, a space and the global number rendered using headings.chapter_number_format. Append title_separator and the title for a numbered chapter with a title. Use the same label in headings, navigation, TOCs and chapter title references. Formatting leaves numeric selectors, model numbers, named unnumbered chapters and author-supplied part titles unchanged. Unnamed parts are forbidden. Single part hidden.

Selection filters only after full validation/numbering. No filter = full export, includes backmatter and requested generated front matter. Any filter = partial, excludes all front/back matter and rendered part headings, even if selector happens to select whole narrative. No visible TOC in partial; EPUB still generates nav for included chapters. Reset physical pagination; preserve original headings and numbering. Within partial scope, chapter heading shown even if only one scene selected. Scene selection never pulls in unselected scene contents. Preserve whole-book order irrespective of user selection order, dedup selections. Unnumbered chapters manually selected by path, or included between numeric range endpoints. Single number selects only that numbered chapter. Range endpoints are inclusive, resolved in global section order, including intervening named chapters and parts' contents. Exclude named sections before/after endpoints. No range syntax for backmatter; explicit backmatter partial selection not supported (full exports only, consistent with critique goal). Reject empty selection/no renderable content. Full book structural validity checked even when not selected; selected export profile checks tag/asset refs for all active scenes. Only selected assets packaged. A missing font used solely by an unselected active style still fails profile validation; unrelated profile never blocks.

Front matter order: half-title, title, copyright (ISBN if supplied), dedication (parsed scene file), visible TOC. No dedicated front epigraph. Full EPUB cover if supplied precedes front matter; partial excludes cover display and package resource. Backmatter after narrative, normal heading/scene pipeline.

Render separators only between included scenes of same chapter. Chapter boundaries require new page where paginated, never unconditional trailing blank page. In EPUB chapter starts separate spine documents; split within chapter can introduce reader-dependent breaks without new headings/TOC entries. Generated page boundaries and explicit pagebreaks coalesce. No paragraph continuation across scene files except normal paragraph adjacency.

## Diagnostics and statistics

Stable diagnostic codes; file and source span when available; related span for mismatched tag. Maintain line-start offset index for fast mapping. Collect across scenes in manifest order; out-of-build paths sorted. Stats count prose words across text nodes (join adjacent inline runs in logical paragraph) using Unicode word segmentation, count before typography, exclude markup/attrs/image captions, generated matter and excluded scenes; report dedication/backmatter separately and totals explicitly. No editor or proofreader features. Backend errors must carry source context if recoverable.
