# Task 05 — Document compilation

**Approved.** The author accepted the smart punctuation deferral and authorized Task 06. Schema and NDJSON remain at version 1.

## Using the compiler

Load a project once and parse all active scenes before selecting content. A source may be reused across profiles. Review its warnings separately from errors returned by either operation.

```rust
use novel::compiler::{Selection, Source};
use novel::project::Project;
use std::path::Path;

let project = Project::load(Path::new("examples/example-novel")).unwrap();
let source = Source::read(&project).unwrap();
let range = Selection::Numbers("1-2".parse().unwrap());
let document = source.compile("epub", &range).unwrap();
assert_eq!(document.toc[1].label, "Interlude");
```

- The selected profile checks all active tags, including dedication and back matter. Empty styles inherit. Missing styles fail with E0301. Print checks include the faces required by nested weight and italic combinations. Glyph coverage and actual rendering remain exporter work.
- Selection uses exact registered narrative paths or intervals of global chapter positions. Overlapping ranges and repeated paths retain each scene once in book order. Numbered labels use decimal or title-case English cardinals. Named chapters retain their titles. Section IDs encode path bytes as hexadecimal with an XML-safe prefix, so distinct paths have distinct IDs.
- The front list orders the optional cover, half-title, title, copyright, dedication and visible contents. A single part has no rendered heading. Partial selections omit part headings, all front matter and back matter. They retain chapter headings and navigation even for an illustration alone. The asset set contains selected resources. The profile retains the original declarations for reference.
- Section starts and block breaks describe page boundaries. A leading full-page image follows the heading on its own page. Consecutive explicit breaks coalesce with generated boundaries and trailing breaks create no extra page. A scene separator requires two included scenes with content in the same chapter. Gaps use the profile default. A selection without renderable scene content fails with E0305.
- Resolved blocks and text runs share immutable style contexts. Each context retains its parent and the originating tag and span, including the nesting needed for relative sizes. Explicit false and normal values reset inherited properties. Literal, protected and transformed runs retain their byte and scalar positions. Opt-in em dash and ellipsis substitutions leave attributes, escaped tokens and existing Unicode punctuation untouched.
- The CLI runs preflight for build requests. Unknown selectors return E0401 and exit 2. Successful resolution reaches E0902 and exit 4 with no artifact. Export, staging, publication and cleanup are outside this milestone.

## Word counts

GNU libunistring 1.1 (Ubuntu libunistring5 1.1-2build1.1) was already installed. A small isolated binding to `u8_wordbreaks` uses the Linux shared library `libunistring.so.5` at link and run time. The Rust segmentation crate was absent from the offline cache. No new software was downloaded. The native dependency is outside Cargo.lock and must be available on other build and runtime hosts.

Stats join inline text per logical paragraph before typography, treating hard line breaks as whitespace. Each Unicode word segment containing a letter or number counts once. Captions, attributes, redaction blocks, punctuation-only segments, excluded files and generated matter contribute no words. Detail rows use registered paths. The final total adds manuscript, dedication and back matter once each.

## Smart punctuation decision requested

Recommend deferring both smart quotes and smart apostrophes. Leave language defaults undecided. The two switches remain independent and off by default. Enabling either produces E0306 during profile validation and compilation. Literal curly punctuation remains available.

I reviewed documented Rust APIs without installing or running those candidates. [SmartyPants 0.1.1](https://docs.rs/smartypants/0.1.1/smartypants/struct.SmartyPants.html) exposes a quote switch without independent apostrophe control or a source-span mapping for replacements. [pulldown-cmark](https://docs.rs/pulldown-cmark/latest/pulldown_cmark/struct.Options.html#associatedconstant.ENABLE_SMART_PUNCTUATION) combines quote, dash and ellipsis conversions during Markdown parsing. Neither API establishes the required handling of dialogue across paragraphs, interrupted speech and nested styles while respecting protected runs and avoiding inferred repairs. The compiler tests verify preservation and explicit rejection. They do not certify either candidate.

## Verification

Linux x86-64, Rust and Cargo 1.85.0, rustfmt 1.8.0 and Clippy 0.1.85.

| Check | Result |
|---|---|
| `cargo fmt --all -- --check` | Passed |
| `cargo clippy --locked --offline --all-targets -- -D warnings` | Passed |
| `cargo test --locked --offline` | 48 passed |
| `cargo build --locked --offline` | Passed |
| `target/debug/novel --project examples/example-novel validate --strict --all-export-profiles` | Three profiles passed, one informational exclusion |
| Example `stats --by-scene` and `stats --by-chapter --format ndjson` | 118 manuscript, 9 dedication, 22 back matter, 149 total |
| Example `build all` | Expected E0902 after resolution, no artifact |
| SHA-256 comparison of all 26 example files | Unchanged |
| `git diff --check` | Passed |

The nested print-face regression initially used the starter profile header alone, which omitted the style tables added by init. The corrected test uses the complete initialized profile and verifies E0303 for an absent bold italic face used solely in the dedication. No private inputs or large generated manuscripts were used. Artifact validators do not apply before exporter implementation.
