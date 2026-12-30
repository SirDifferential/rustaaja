# Paperback PDF

Run `rustaaja-cli build pdf` to write `build/paperback.pdf`. Supply an ISBN-13 and the font files named in `export-profiles/paperback.toml`. Install the [PDF tools](../../README.md#linux) first. The output is a PDF 1.7 interior with embedded font subsets, without a cover, annotations or document metadata.

The starter profile uses black text on white paper, facing pages, 6.14in × 9.21in trim and 0.125in bleed on top, bottom and outside only. Set trim-relative margins to 0.76in inner, 0.40in outer and 0.75in vertical. Recheck the gutter against final page count. Use author-supplied EB Garamond at 11pt with 1.2em line height, 1em paragraph indent, justification and hyphenation. Require explicit glyph coverage for block characters. The synthetic example retains its licensed fixture fonts.

## Print export profile

Use the [starter profile](../../cli/src/project/templates/paperback.toml) with the [common profile settings](STYLE_SYSTEM.md). Dimensions accept `mm`, `cm`, `in` and `pt`.

| Table | Settings |
| --- | --- |
| `page` | Set `trim_width` and `trim_height`. With `facing_pages = true` (default), inner and outer margins swap on alternate pages. |
| `bleed` | Set `top`, `bottom`, `inner` and `outer` outside the trim. Each defaults to zero. |
| `margins` | Set all four distances inside the trim. Leave room for headers, page numbers and a positive text area. |
| `body` | Supply `font`, `font_size`, `line_height` and `paragraph_indent`. Justification and hyphenation default to enabled. |
| `chapters` | `start_on` accepts `next-page` (default), `recto` or `verso`. `first_paragraph_indent` defaults to false. |
| `parts` | Same start options as chapters, defaulting to `recto`. A single part has no title page. |
| `headers` | Enabled by default. The `recto` template defaults to `{author}` and `verso` to `{book_title}`. Both also accept `{chapter_title}` and literal text. |
| `page_numbers` | Enabled by default. Set `position` to `center` (default), `inner` or `outer`. |
| `pagination` | Set `frontmatter` to `roman` (default), `arabic` or `continuous`. |

Recto is the right-hand page and verso the left. For non-facing pages, use `next-page` for both start policies. Inner then means left and outer means right. With Roman or Arabic preliminaries the main text restarts at 1 on a recto, inserting a counted blank if necessary. Continuous numbering starts on the first physical page. Selections start at 1.

Headers and page numbers use 9 pt type. Blank pages, part titles, full-page plates and generated title, copyright and dedication pages count without showing headers or numbers. The contents page can show its number. See the [print decisions](../print.md) for gutter and page-count limits.

## Image colour and transparency

The PDF exporter accepts embedded grayscale and colour illustrations without a profile switch. The artifact check accepts one, three or four image components. Text and background styles still require grayscale values. The existing page and gutter checks do not certify a colour print product.

The PDF stage detects PNG alpha channels and `tRNS` transparency before the first image data chunk. For each such asset, including print overrides and separators, ImageMagick (`magick` or `convert`) composites a private copy onto white and removes alpha. This uses the system PNG decoder and compositor without adding a linked dependency to the compiler. JPEGs and opaque PNGs without alpha or a transparency key bypass this step. Only generated staging names reach the tool, with the input format fixed to PNG.

Require an opaque output of the original pixel dimensions. Keep the final PDF mask and soft mask check (`E0502`) and all placement and resolution checks. A missing converter (`E0602`), failed conversion (`E0501`) or invalid output (`E0502`) stops publication. EPUB and ODT continue to embed the original or the replacement selected by their own profile.

## Image resolution

PDF profiles may set `minimum_ppi` under `[images]` to a positive integer. The default is 300. The setting applies to full-page, in-flow and separator images. The compiler checks the unrounded effective resolution at the planned placement, including bleed and crop, and verifies the rendered resolution again with Poppler. It preserves the chosen file's pixels.

With [image overrides](STYLE_SYSTEM.md#image-overrides), `rustaaja-cli validate --export-profile paperback` and PDF builds measure the replacement at every active mapped placement before selection. A low-resolution replacement in another chapter can therefore block a partial build. Each below-recommendation placement warns once if it meets the minimum. Images without an override retain the normal export-time check for selected placements.

- Below the configured minimum, the build fails. A source placement error reports `E0303` and a failing artifact check reports `E0502`.
- At or above the minimum but below 300 ppi, each placement produces a `W0504` warning with the source path and effective resolution. The existing warning above 600 ppi still applies.
- With `--strict`, warnings block publication and retain their original severity. Lowering the minimum for a proof does not change provider requirements.

## Layout

Each chapter begins new page or configured parity, including named chapters and backmatter. Coalesce page breaks; no final trailing blank page. Part headings on dedicated page when rendered. `fullpage` scales proportionally to fill the sheet through the bleed and crops excess according to the anchor. `fullpage-fit` scales the complete image to the requested fraction of the text width or the available text height, whichever limits it first. Center it on the text area using the physical page’s inside and outside margins. Suppress header/footer, count page; neighboring boundary does not create accidental blank page. In-flow images fit text area width percent, preserve aspect ratio, may float within reasonable local section to avoid awkward breaks without changing reading order or separating captions; no float crossing chapter boundary. Scene separators centered and not stranded. First paragraph indent behavior at chapter start as configured.

Full builds include enabled front matter and a contents page with final logical page labels. Disabling the copyright page leaves the ISBN requirement in place and produces a warning. A heading before opening plates remains the contents target. Each plate has its own page and the prose resumes without repeating the heading.

## Artifact checks

Before publication the compiler checks page count, trim and bleed geometry, gutter size, embedded fonts, images, running text, page labels and contents references. The paperback profile requires 24–828 pages, including intentional blanks. The same minimum applies to selections. Use an ODT or EPUB for shorter excerpts. Inspect the final layout and image crops before ordering a proof.

## Page openings

Use the [measured opening layout](../print.md#page-openings) for full and selected chapters. Measure from trim, excluding bleed. Center generated display text within the facing text area. Half-title and title use uppercase display, with a reserved subtitle line before the author gap. Center the copyright block and the dedication heading and default text. Keep contents labels and page numbers in aligned columns under a centered heading.

Use regular 24 pt headings. Numbered chapters have a larger gap before prose than named, unnumbered chapters. Allow the first paragraph’s top spacing to overlap that gap. Later paragraphs retain their configured spacing. Apply no extra gap to prose following a full-page illustration.

## Transparency verification

Tested on Linux with Rust 1.85.0, ImageMagick 6.9.12-98 Q16, Typst 0.15.1, qpdf 11.9.0 and Poppler 24.02.0. The offline locked Clippy check for all targets with local proofreading and warnings denied, `cargo fmt --all -- --check`, `cargo test --locked --offline --test pdf paperback_preserves_rgb` and `CARGO_NET_OFFLINE=true ./test.sh -DRUSTAAJA_LOCAL_PROOFREADING=ON` passed. Extracted pixels confirmed white backgrounds, solid black lines and blended red edges. The cross-format fixture verified original PNG bytes in EPUB and ODT and preserved prior outputs on conversion failure. A restricted PATH reproduced the missing-tool diagnostic. Only ImageMagick 6 was installed for live testing. No physical print proof was made.
