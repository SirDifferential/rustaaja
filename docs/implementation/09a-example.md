# Task 09a — Public example checkpoint

**Source conversion and proof builds passed. Author review remains open.** The author explicitly authorized the compiled novel as a public CC BY 4.0 example. This exception is limited to the [new example](../../examples/wanderers-journal-2/README.md). Original projects, exports, working materials, third-party media and build products stay ignored. No product importer, new markup, schema change or downloads.

## Resume here

Start with [09b — Example review](../../tasks/09b_EXAMPLE_REVIEW.md). Record the author's media, identifier and presentation decisions before changing the proof edition or accepting Task 09. The canonical source now lives in `examples/wanderers-journal-2/`. It requires no conversion tools. Rebuild from the checked source, and preserve author edits. Do not rerun extraction over the example.

Local files under ignored `target/09a/` include `run.log`, `regression.log`, `pages.png`, the public source ZIP, disposable reconciliation scripts and a private `media-review/` copy. Keep that directory private. Only the ZIP contains exactly the 85 public source files. A clean checkout can reproduce the public outputs using the compiler alone. Private proof copies require the original materials.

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
