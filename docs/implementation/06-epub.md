# Task 06 — Reflowable EPUB

**Ready for author acceptance.** Task 05 and the smart punctuation deferral were approved. Project and protocol versions remain 1.

## Reproduce the example

Run from the repository root with the tools below on PATH.

```sh
cargo build --locked --offline
target/debug/novel --project examples/example-novel build epub --strict
target/debug/novel --project examples/example-novel build epub --chapters 1-2 --strict
epubcheck examples/example-novel/build/epub.epub
epubcheck examples/example-novel/build/epub-partial-520806b670833b8f.epub
```

| Example | EPUBCheck version | EPUB version | Spine items | Fatal, errors, warnings |
|---|---|---|---|---|
| Full | 5.2.1 | 3.3 | 16 | 0, 0, 0 |
| Chapters 1–2 including Interlude | 5.2.1 | 3.3 | 5 | 0, 0, 0 |

Repeated full builds were byte-identical. The full SHA-256 was `529cc50c75f72f5624544b1bf8894acd79b57ed45ab19fd7bb37d5e04af762e6`. The partial SHA-256 was `6603dce67fc478ff7de07cba1e3ff223a75f7d29acdda1cda75fe4416124af4a`. All 26 original example files matched their pre-build SHA-256 values. Generated files stay in the ignored build directory.

## Decisions

- Target the [W3C EPUB 3.3 Recommendation of 13 January 2026](https://www.w3.org/TR/epub-33/). Its package version attribute is `3.0`. Pin [EPUBCheck 5.2.1](https://github.com/w3c/epubcheck/releases/tag/v5.2.1) and verify the version and JSON report. The OCF archive starts with the stored mimetype without extra fields, followed by deterministic member order and fixed ZIP timestamps. The container points to `EPUB/package.opf`.
- Use the profile ISBN when present. Otherwise encode the exact title, subtitle, author, language and edition as a compact JSON array of UTF-8 strings. The first 128 SHA-256 bits with UUIDv8 version and RFC variant bits form the identifier. Partial builds share the book identity. Use publication date at midnight UTC for deterministic modified metadata or the fixed 2000-01-01 UTC epoch when absent. Omit an unknown publication date from publication metadata and visible matter. The modified value is a reproducibility convention, independent of actual build time.
- The spine uses the resolved front matter, ordered sections and named back matter. Skip an empty copyright page. Emit mandatory hierarchical navigation, with a spine entry only for visible contents. Each link points to a single heading. Opening full-page art follows that heading in separate documents. Later prose resumes without another heading. Explicit page breaks split documents at resolved boundaries.
- Count UTF-8 bytes including document wrappers and closing tags. Split between blocks, close and reopen active style scopes and keep each paragraph intact. W0501 flags a paragraph that exceeds the soft target. Never split the text of that paragraph.
- XML content and attributes are escaped. Package filenames are generated ASCII names. Typed, scoped CSS uses registry classes, relative dimensions, declared selected font faces and leaf decorations for nested resets. Ordinary prose keeps reader font and size. Images preserve proportions, captions and alternate text. The same file can serve as both cover and illustration. A partial including that illustration retains its image bytes without cover metadata or display.
- Info-ZIP handles compression, member listing and integrity checking. The staged ZIP header is inspected directly. EPUBCheck checks XHTML, CSS, package, spine, navigation, IDs and references. The exporter checks the report against the staged member set, rejects scripts, foreign or missing references and unreferenced assets. Subprocess output remains outside NDJSON. W0502 surfaces validator warnings. Strict mode blocks publication on warnings. Missing or incompatible tools report E0602.
- A nonblocking Linux directory lock protects publication. The ownership index records target, profile and selected scene paths in book order. The partial suffix uses the first 16 hexadecimal digits of SHA-256 over this compact JSON record. Conflicting or unowned destinations are refused. The compiler compares input and output file identities and change times again before publishing. Private staging is confined to the build directory. Ownership is renamed first, then the validated artifact replaces its destination by same-filesystem rename. A failed final rename can leave a reserved entry without a new file. The two renames are individually atomic. E0603 reports build conflicts. The CLI emits an artifact event only after successful replacement.

## Verification and limits

Linux x86-64, Rust and Cargo 1.85.0, rustfmt 1.8.0, Clippy 0.1.85, Info-ZIP Zip 3.0 and UnZip 6.00, GNU sha256sum 9.4, EPUBCheck 5.2.1 and OpenJDK 21.0.13.1. Integration tests also use xmllint with libxml2 2.9.14 and network access disabled. All software was already installed. No Cargo dependency changes.

| Check | Result |
|---|---|
| `cargo fmt --all -- --check` | Passed |
| `cargo clippy --locked --offline --all-targets -- -D warnings` | Passed |
| `cargo test --locked --offline` | 54 passed, including six EPUB integration tests |
| `cargo build --locked --offline` | Passed |
| Full and range builds, then independent EPUBCheck JSON reports | Passed as recorded above |
| `git diff --check` | Passed |

Tests exercise linked navigation, cover display and omission, art-only selection, two consecutive illustrations, Chapter Twenty-One, nested font scopes across splits, plain text after styles, literal URLs, escaping, scoped CSS, asset deduplication and deterministic bytes. Fault tests cover missing and noisy failing validators, strict oversized paragraphs, concurrent builds, changed sources and unowned destinations. No private inputs were used.

Reading systems can override fonts, CSS, viewport fitting, pagination and document breaks. No reader matrix, large-manuscript benchmark or visual parity claim was made. The current packager buffers generated content and selected asset bytes in memory. Publication checks detect ordinary concurrent edits without providing a transaction against arbitrary writers. Combined publication and cleanup remain Task 09 work. ODT and PDF validators do not apply to this milestone.
