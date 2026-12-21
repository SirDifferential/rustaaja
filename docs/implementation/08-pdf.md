# Task 08 — Paperback interior

**Approved.** The author authorized Task 09. Schema and protocol remain at version 1. No downloads or new Cargo dependencies.

## Use

Run these commands from the software repository with PROJECT pointing at a prepared book.

```sh
cargo build --locked --offline
target/debug/novel --project "$PROJECT" validate --export-profile paperback --strict
target/debug/novel --project "$PROJECT" build pdf --strict
target/debug/novel --project "$PROJECT" build pdf --chapters 3 --strict
```

The full default output is `build/paperback.pdf`. Selections keep their global chapter labels, omit the front and back matter and receive separate filenames. The [approved print decision](01-feasibility.md) applies to both. The 24-page minimum after rounding to even can prevent short selections. Allowing a warning for shorter excerpts remains an author decision.

## Implementation and checks

- Rust resolves styles and transformed text across active scenes before selection. A missing glyph reports the scene, source span, face and Unicode value. Explicit variable faces can supply regular and bold when their weight axis covers the requested weights. Assign block characters to a font with the glyphs. EB Garamond alone failed on U+2580 in the example.
- The [fixed Typst program](../../src/pdf/interior.typ) receives JSON and staged assets under generated names. System and bundled fonts are disabled. The job uses a fixed timestamp and treats engine warnings, including convergence warnings, as failures. Literal Typst commands in the manuscript remained text.
- Typst 0.15.1 provides page layout, mirrored bleed, automatic flow and contents references. Rust reads the engine's section locations and compares them with final PDF labels, printed headings, folios and contents numbers. A dedicated illustration stays separate from its heading. A visible separator after a plate travels with the next prose. Two adjacent plates have no room for a visible divider.
- qpdf 11.9.0 supplies the PDF parser, JSON object interface and deterministic rewrite. This uses the installed maintained parser without adding a PDF crate or implementing PDF syntax. Rust removes the Info and catalog metadata references, then checks the rewritten file, including raw page boxes, labels and plate transforms. Poppler 24.02.0 supplies independent text coordinates, font, page and raster inspection. The stage must pass checks before publication.
- The [KDP submission guidelines](https://kdp.amazon.com/en_US/help/topic/G201857950) give 24–828 pages for the trial black-on-white 6.14 × 9.21 inch format. The exporter checks final gutter size, [bleed and margins](https://kdp.amazon.com/en_US/help/topic/GVBQ3CMEQW3W2VL6), minimum type size, effective image resolution and file size. Other trims warn that their maximum page count needs confirmation.

## Reproduction and evidence

On Linux with Rust and Cargo 1.85.0, formatting, Clippy, build, all 66 tests and whitespace checks passed.

```sh
cargo fmt --all -- --check
cargo clippy --locked --offline --all-targets -- -D warnings
cargo build --locked --offline
cargo test --locked --offline
git diff --check
```

The six [PDF integration tests](../../tests/pdf.rs) use a disposable public example copy. The fixture replaces the lantern with the Task 01 grayscale chart, sets the full-page crop to right and the in-flow width to 85%, and uses DejaVu Sans Mono in the epigraph. It adds 23 short page-break examples in chapter 3. The variable-font test uses the two EB Garamond files under `/usr/local/share/fonts/eb-garamond`. A separate prose test exercises automatic flow. Additional cases cover reset modes, parity, non-facing pages, disabled running furniture, missing assets and preservation of a prior PDF on failure.

The unchanged public example passed strict validation of all three profiles. Its full-page art correctly blocked publication at 41.2 ppi. The source checksums matched after testing.

Local review copies under ignored `target/08-proof/` use a custom inline style for the blocks. Repeated strict builds compared byte-for-byte equal locally. The two full interiors have 42 pages and the chapter 3 excerpt has 24. All passed `qpdf --check`. Inspected representative renders with `pdftoppm` and measured the DejaVu proof with `pdfinfo -box`, `qpdf --json`, `pdffonts`, `pdfimages -list` and `pdftotext -tsv`.

| Check | Observed |
|---|---|
| Sheet and trim in points | 451.08 × 681.12. Recto trim [0, 9, 442.08, 672.12], verso [9, 9, 451.08, 672.12]. Effective crop and bleed match the sheet. |
| Front matter | Printed ISBN 9780000000002 on page 3. Contents on v. Blank vi before Foreword at physical 7, logical 1. |
| Printed contents | 1, 2, 3, 4, 8, 9, 11, 12, 36 matched the part, chapter and back matter anchors. |
| Chapter 1 | Heading on physical 10, plate on 11, prose on 12. Right crop placed a 544.896 × 681.12 pt image at x = −93.816 pt, 317 ppi. Caption and in-flow chart together at 567 ppi. |
| Prose | 11 pt indent and 13.2 pt baseline step. Alternating title and author. Unicode blocks and em dash survived extraction. |
| Parity and ending | Blank physical 16 before Part Two on 17. Final back matter on 42 without a trailing blank. |
| Garamond variant | Embedded Unicode subsets for EB Garamond, DejaVu Serif blocks and DejaVu Sans Mono epigraph. The shorter setting fits the captioned chart on page 12. |

These are synthetic proofs. No private manuscript run, provider upload, physical proof or cover work was performed. Provider acceptance, PDF/X and CMYK remain unverified. External integration follows in Task 09.
