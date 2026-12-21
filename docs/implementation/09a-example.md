# Task 09a — Public example checkpoint

**Source conversion and proof builds passed. The author accepted the illustrated layout and requested Task 10.** The author explicitly authorized the compiled novel as a public CC BY 4.0 example. This exception is limited to the [new example](../../examples/wanderers-journal-2/README.md). Original project bundles, exports, working materials and build products stay ignored. The author subsequently cleared the images for inclusion. No product importer, new markup, schema change or downloads.

## Page opening review

The author requested the dominant spacing of the hand-fixed print document. I inspected the paragraph properties and rendered a disposable copy with Writer. Of 22 numbered chapters, 21 shared the heading position and 19 shared the first text position. The example uses these positions wherever prose or an epigraph follows the heading directly. Three numbered chapters instead open with dedicated plates. The synopsis remains an ordinary part with its own chapter.

The table gives the top of Poppler text bounds in points below the page edge, excluding PDF bleed. These are measurements with EB Garamond. Other fonts and editors can change the bounds.

| Element | Reference | PDF | Writer |
| --- | ---: | ---: | ---: |
| Half-title | 178.4 | 178.7 | 178.4 |
| Title | 34.4 | 34.7 | 34.4 |
| Author | 512.6 | 512.8 | 512.8 |
| Copyright start | 365.6 | 365.9 | 365.6 |
| Dedication heading | 224.2 | 224.0 | 224.0 |
| Dedication text | 273.1 | 272.9 | 272.9 |
| Contents heading | 40.8 | 41.0 | 41.0 |
| First contents entry | 74.4 | 74.7 | 74.3 |
| Numbered heading | 203.4 | 203.4 | 203.5 |
| First text on numbered opening | 329.4 | 329.4 | 329.3 |
| Unnumbered heading | ~205 | 205.6 | 205.5 |
| Ordinary prose after unnumbered heading | ~257 | 257.3 | 257.3 |
| Part title | ~236 | 236.0 | 235.5 |

The 40 pt titles use uppercase display. A 24 pt subtitle, when supplied, sits below the title, followed by four inches of space before the 20 pt author. The example has no subtitle, so the layout reserves its line. Copyright uses 10 pt single-spaced text. The shorter CC BY notice and test ISBN take four lines instead of six, leaving about 26 pt more white space at the bottom. No text was added to fill the gap. The contents heading is centered and the entries retain their column alignment. The example ODT now enables the full front matter, references EB Garamond, and uses 12 pt single spacing on 6.13 × 9.25 inch pages with equal side margins. It retains one master page. PDF keeps its existing trim, bleed, running heads and facing margins. No schema changes or copied page styles.

### Verification

Rust 1.85.0, Typst 0.15.1, qpdf 11.9.0, Poppler 24.02.0 and LibreOffice 24.2.7.2. The following passed with 75 tests, including Writer edit, index refresh and save-copy checks.

```sh
cargo fmt --all -- --check
cargo clippy --locked --offline --all-targets -- -D warnings
cargo build --locked --offline
cargo test --locked --offline
git diff --check
p=examples/wanderers-journal-2
target/debug/novel --project "$p" validate --all-export-profiles --strict
target/debug/novel --project "$p" build all
target/debug/novel --project "$p" build odt --chapters 1-2
```

Staged validators passed for EPUB, ODT and the 273-page PDF. The ODT produced 319 pages in the local headless Writer conversion. Poppler bounding boxes confirmed all 22 numbered heading positions and all 19 same-page text starts in both outputs. A visual comparison covered the five front pages and an epigraph opening. The source bundle was refreshed and all 13 plates checked in order. The expected warnings are one W0503 for the ODT font and six W0504 for the paperback images. The example needs non-strict ODT, PDF and combined builds. The author accepted the illustrated layout and requested Task 10.

## Earlier illustrated edition checks

The author confirmed that the supplied images are owned by their corporation and licensed CC BY 4.0. The current public source replaces the initial placeholders with the original cover, six interior JPEGs and seven score PNGs. All seven JPEGs match the supplied EPUB byte for byte. Every score pixel was opaque with equal red, green and blue components. Grayscale PNG re-encoding removed redundant channels, and comparing decoded RGBA bytes confirmed all seven pages are pixel-identical.

The author selected the compact images for the demo. The full EPUB displays the cover and 13 complete images using proportional containment in individual spine items. The ODT has 13 interior images. Strict validation, EPUBCheck and the ODT checks passed. The text audit again matched all 3,856 EPUB paragraphs and 3,855 ODT paragraphs. The refreshed public ZIP at `target/09b/wanderers-journal-2.zip` contains 86 project files.

The original 300 ppi default rejects the first illustration at 149.6 ppi. In an isolated working copy for a one-time demo, the full-page resolution check reported warnings instead of blocking publication. No public compiler change was made. The labeled 263-page `target/09b/wanderers-journal-2-demo.pdf` passed the remaining structural and layout checks and qpdf inspection. Poppler reported matching horizontal and vertical resolution for every plate, 108–159 ppi for illustrations and maps and 352 ppi for the score. Print uses proportional center cropping through bleed. Reviewed pages 15, 35, 68, 69, 247 and 256. The outer ring of the page 69 map extends beyond the sides as expected for this crop. This proof is for layout review only.

### Approved PDF profile override

The author approved `[images].minimum_ppi` in PDF profiles. The illustrated example uses 100 ppi, with 300 ppi as the compiler default and warning threshold. The normal compiler now reproduces the illustrated layout directly. The earlier isolated proof is historical.

From `examples/wanderers-journal-2/`, `novel build pdf` and `novel build all` produced identical 263-page PDFs. Each run reported six `W0504` warnings for the JPEGs at 108.2–158.6 ppi. The seven score pages meet the recommended resolution. The combined chapters 1–3 selection passed with two warnings. A full `novel build all --strict` returned exit 1 with six warnings and zero errors. Checksums confirmed all three previous artifacts, their ownership manifest and the input files were preserved.

Formatting, Clippy, locked offline build, all 73 regression tests and `git diff --check` passed on the Task 09 toolchain. The new tests cover fractional resolution before rounding, strict and non-strict outcomes, in-flow and full-page placements and PDF-only positive integer validation. The refreshed source ZIP contains the updated paperback profile.

## Resume here

Start with [09b — Example review](../../tasks/09b_EXAMPLE_REVIEW.md). See the [release review](10-release.md) for current status. The canonical source now lives in `examples/wanderers-journal-2/`. It requires no conversion tools. Rebuild from the checked source, and preserve author edits. Do not rerun extraction over the example.

The remainder of this report describes the original placeholder trial. Local files under ignored `target/09a/` include `run.log`, `regression.log`, `pages.png`, the public source ZIP, disposable reconciliation scripts and a private `media-review/` copy. Keep that directory private. Only the ZIP contains exactly the 85 public source files. A clean checkout can reproduce the public outputs using the compiler alone. Private proof copies require the original materials.

## Compile selection and transcription

The active output was EPUB 3. Content scope was Included, filtering was off and the compile group referred to the draft root. The active format adds the Ebook front matter folder containing the dedication and cover. All 60 text items in the draft were included in binder order. The empty front folder had no text. Excluded research, alternative front material, notes and snapshots were outside this selection.

LibreOffice Writer 24.2.7.2 converted only those 60 text documents and the dedication into temporary UTF-8 text. Python 3.12 standard library XML and ZIP tools aligned them with the supplied EPUB spine. The original source supplied paragraph text, casing and scene boundaries. The exported book identified intentional emphasis, epigraphs, the lone bold expression, visible URLs and image order. Removed internal style markers and one machine-local image reference. No generated uppercase transformations, CSS, editor fonts or empty layout paragraphs were carried over.

- 60 files remain registered as scenes, plus the separate dedication. Synopsis has an unnumbered chapter titled *To Rob a God*. Part One and Part Two contain 10 and 12 numbered chapters with 30 and 23 scenes. The five remaining scenes form Bloopers and Appendix. Two appendix titles are plain bold labels without additional navigation.
- 372 inline emphasis ranges, 27 epigraph blocks covering 101 nonempty paragraphs, one original bold expression and two appendix labels. All six URL destinations stay visible.
- Opening images follow the chapter heading. Two consecutive plates open chapter 6. Six art scenes and seven score pages retain full-page positions. A visible rule separates narrative scenes except at dedicated image boundaries.
- The public example uses 13 original typographic placeholders rendered with Typst and pdftocairo at 310 ppi. The EB Garamond variable faces are unmodified and accompanied by the OFL. The print identifier is the existing synthetic fixture ISBN, labeled for testing. The original cover is omitted.

## Measurements and checks

Linux x86-64, debug executable and the [Task 09 toolchain](09-integration.md). Strict validation found three profiles, 60 scenes, zero exclusions and no warnings. Stats reported 112,356 manuscript words, 1,159 back matter words and 8 dedication words, totaling **113,523**.

```sh
p=examples/wanderers-journal-2
target/debug/novel --project "$p" validate --all-export-profiles --strict
target/debug/novel --project "$p" stats
target/debug/novel --project "$p" build all --strict
target/debug/novel --project "$p" build odt --chapters 1-2 --strict
target/debug/novel --project "$p" build all --chapters 1-3 --strict
cargo fmt --all -- --check
cargo clippy --locked --offline --all-targets -- -D warnings
cargo test --locked --offline
git diff --check
```

All passed, including 69 regression tests. Linux wait4 maximum RSS includes child high-water marks and does not sum concurrent memory. No 500k-word trial was generated.

| Run | Seconds | Maximum RSS in KiB | Outcome |
|---|---:|---:|---|
| All-profile validation | 1.14 | 17136 | Passed |
| Full build | 7.34 | 294616 | EPUB, ODT, 263-page PDF |
| Critique ODT, chapters 1–2 | 0.38 | 17108 | Separate file |
| Combined selection, chapters 1–3 | 4.11 | 309360 | EPUB, ODT, 35-page PDF |
| Full repeat | 7.32 | 299300 | All three files byte-identical |

Source checksums remained unchanged. After removing the new markup and generated labels, all 3,856 compiled prose paragraphs matched the corresponding plain source paragraphs exactly. XML extraction found them in order in the EPUB. ODT retained all 3,855 expected paragraphs with the dedication excluded by profile. For PDF extraction a separate letter-only comparison accounting for ligatures, running heads and wrapping found every paragraph in order. That comparison cannot establish punctuation fidelity. Visual review covered contents, a plate, an opening epigraph, body text and the two appendix sections. Poppler reported 13 grayscale images at 310 ppi.

The private media review EPUB and ODT also passed strict builds and paragraph checks. The review uses copies of the original compiled images including seven score pages, one of which was a linked file in the source. Print correctly failed at 149.6 effective ppi for the first illustration. The six available illustrations and maps are only 792–1000 pixels wide. Embedded score pages include transparency. No resolution override, artificial upscaling or claim of provider acceptance.

The Git allowlist and public ZIP file lists match all 85 intended example files. No raw inputs, scratch material, original artwork or generated books are included. No commit, push or release was performed.
