# Production print PDF

The minimum tool versions are Typst 0.15.1, qpdf 11.9.0 and Poppler 24.02.0. Newer releases must pass the same artifact checks. See the [approved feasibility report](implementation/01-feasibility.md). Produce an untagged PDF 1.7 paperback interior with embedded font subsets. Exclude PDF metadata (including Creator and XMP), bookmarks and annotations from KDP output. Keep bibliographic data in project files and printed matter. No cover generation or spreads.

The starter profile uses black ink on white paper, facing pages, 6.14in × 9.21in trim and 0.125in bleed on top, bottom and outside only. Set trim-relative margins to 0.76in inner, 0.40in outer and 0.75in vertical. Recheck the gutter against final page count. Use author-supplied EB Garamond at 11pt with 1.2em line height, 1em paragraph indent, justification and hyphenation. Require explicit glyph coverage for block characters. The synthetic example retains its licensed fixture fonts.

## Print export profile

Common keys in STYLE_SYSTEM. Target pdf requires [page] trim_width/trim_height physical, facing_pages bool default true. [bleed] top,bottom,inner,outer nonnegative physical default 0mm. [margins] inner,outer,top,bottom nonnegative physical required, measured inward from trim edges. Validate positive usable area and engine/provider constraints. On recto inner is left; verso inner is right; swap outer bleed and margins. Non-facing uses inner=left, outer=right, no recto/verso start policy except next-page. Bleed expands media/bleed boundary outward, not content margins. Trim and bleed box handling must be verified against provider; never claim PDF/X or CMYK compliance without tests.

[body] font required, font_size, line_height, paragraph_indent required, justify/hyphenation per style contract. Fonts face paths explicit, embed referenced faces, validate glyph coverage (including block glyphs) and actual embedding; no silent substitutions. Language book-level. Engine handles line breaking, hyphenation, justification, ligatures, kerning, widows/orphans where supported; Task 01 records capabilities and defaults, do not implement own typesetting.

[chapters] start_on = next-page (default), recto, verso; first_paragraph_indent bool default false.
[parts] start_on = recto (default), next-page, verso. Multi-part full exports always dedicated part title page; suppress sole part heading/page. Next chapter starts according to chapter policy; do not force blank pages except parity or explicit pagebreak.
[headers] enabled bool default true; recto/verso optional strings (defaults "{author}" and "{book_title}"), allowed placeholders {chapter_title},{author},{book_title}, literal text; no engine expressions. Center headers at 9pt. Header clearance must fit margins. No headers/footers on blank, part title, fullpage illustration and generated title/copyright/dedication pages.
[page_numbers] enabled bool default true; position outer, center (default), inner. Use 9pt. Hide on blank/part title/fullpage image and generated title/copyright/dedication, count physical pages. TOC page may show number.
[pagination] frontmatter = roman (default), arabic, continuous; roman uses lower Roman labels, main resets Arabic 1; arabic uses Arabic front labels then resets main 1; continuous counts from first physical page with no reset. Insert a counted blank before an Arabic reset if needed to start on recto. Parity based on physical page ordinal (first recto), never logical label. In partial exports start main at 1. Blank inserted pages count; suppress headers/footers. Logical labels used for page-numbered TOC.

## Image resolution

PDF profiles may set `minimum_ppi` under `[images]` to a positive integer. The default is 300. The setting applies to full-page, in-flow and separator images. The compiler checks the unrounded effective resolution at the planned placement, including bleed and crop, and verifies the rendered resolution again with Poppler. It preserves the original pixels and placement.

- Below the configured minimum, the build fails. A source placement error reports `E0303` and a failing artifact check reports `E0502`.
- At or above the minimum but below 300 ppi, each placement produces a `W0504` warning with the source path and effective resolution. The existing warning above 600 ppi still applies.
- With `--strict`, warnings block publication and retain their original severity. Lowering the minimum for a proof does not change provider requirements.

## Layout

Each chapter begins new page or configured parity, including named chapters and backmatter. Coalesce page breaks; no final trailing blank page. Part headings on dedicated page when rendered. Fullpage images dedicated pages with cover-fit proportional scaling to media extent defined by trim+edge bleed, no stretching; crop excess using crop anchor (center/top/bottom/left/right), centered orthogonal axis. Suppress header/footer, count page; neighboring boundary does not create accidental blank page. In-flow images fit text area width percent, preserve aspect ratio, may float within reasonable local section to avoid awkward breaks without changing reading order or separating captions; no float crossing chapter boundary. Scene separators centered and not stranded. First paragraph indent behavior at chapter start as configured.

Generated pages fixed order per model, copyright includes required ISBN even if copyright page manually disabled (profile may disable page; ISBN remains required metadata, warn if not printed). TOC in full if enabled with part/chapter/backmatter headings and actual final logical page labels. Engine recalculates until stable; detect iteration failure. TOC page references target part and chapter headings. Before opening full-page illustrations, give the chapter heading its own page, then render the art in order and any prose without repeating the heading. Omit scene entries. Omit interactive links.

## Artifact checks

Before publish: successful external engine exit, valid readable PDF nonempty pages, inspect physical boxes and consistent facing geometry, embedded expected fonts and glyphs, no unexpected crops/blank page, TOC actual labels, any provider-required preflight from approved gate. Make preflight errors actionable. Visual inspect representative layouts in small fixture and external manuscript. Verify metadata removal and reproducibility. No engine template injection: typed values and escaped text/assets, no raw source passthrough. Temporary inputs live in staging, not source. No claim of provider acceptance unless actually verified.

## Page openings

Use the [measured opening layout](implementation/09a-example.md#page-opening-review) for full and selected chapters. Measure from trim, excluding bleed. Center generated display text within the facing text area. Half-title and title use uppercase display, with a reserved subtitle line before the author gap. Center the copyright block and the dedication heading and default text. Keep contents labels and page numbers in aligned columns under a centered heading.

Use regular 24 pt headings. Numbered chapters have a larger gap before prose than named, unnumbered chapters. Allow the first paragraph’s top spacing to overlap that gap. Later paragraphs retain their configured spacing. Apply no extra gap to prose following a full-page illustration.
