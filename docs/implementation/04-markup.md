# Task 04 — Markup and semantic model

**Ready for author acceptance.** The author directed work to proceed after Task 03. Schema and protocol remain at version 1. No new dependencies or downloads.

## Implemented

- `novel validate` parses the registered scenes in manifest order, including back matter, then the optional dedication. The separate parse phase runs before structural and selected profile reporting. Exclusions remain informational. `tree` still checks structure without reading scene contents.
- `markup::parse` accepts original bytes, a project-relative path and the registry. It returns a scene with indexed line starts, typed blocks and inline nodes, or diagnostics without a partial scene. Offsets are half-open UTF-8 bytes. Columns count Unicode scalars from one. CRLF counts as one newline. Escaped runs retain their own source spans and protection for typography.
- The lexer recognizes registry-defined tags, quoted attributes, escapes, images and page breaks. Image percentages retain the decimal spelling and must be within 1% through 100%. The paragraph parser trims and collapses ordinary whitespace across inline transitions, preserves Unicode spaces and applies the innermost block's line mode.
- `Project::parse_manuscript` links parsed scenes by path to the ordered manifest, records used tags and referenced images, and checks image confinement, type and dimensions through the existing asset checks. Repeated valid references share one check per path. An invalid manuscript yields diagnostics and no usable manuscript.
- Diagnostics include related opening spans for crossed tags. A fatal syntax error stops that scene. Validation continues with other registered files and the dedication. It does not repair input or render partial content. A structural failure that prevents manifest traversal can stop the operation earlier.

## Resource bounds

The parser scans input forward with byte and scalar positions, using line and paragraph buffers and explicit style stacks. It processes each token a bounded number of times, with ordered registry lookups. The nesting guard rejects more than 256 simultaneous inline and block styles with E0205 to bound recursive traversal and destruction of the semantic tree. No word, scene or chapter size cap was introduced. No large corpus was generated.

## Verification

Linux x86-64, Rust and Cargo 1.85.0, rustfmt 1.8.0 and Clippy 0.1.85. All commands passed offline.

| Check | Result |
|---|---|
| `cargo fmt --all -- --check` | Passed |
| `cargo clippy --locked --offline --all-targets -- -D warnings` | Passed |
| `cargo test --locked --offline` | 35 passed, including 10 markup tests and 15 project tests |
| `cargo build --locked --offline` | Passed |
| `target/debug/novel --project examples/example-novel validate --strict --all-export-profiles` | 8 scenes and dedication parsed, 3 profiles checked, 1 excluded alternative, no warnings or errors |
| Same invocation with `--format ndjson` | 10 sequential events, matching phase pairs and terminal exit 0 |
| Sorted SHA-256 file lists before and after both validations and `tree --format ndjson` | All 26 files unchanged |

Grammar fixtures cover protected punctuation, literal brackets and backslashes, combining characters, non-BMP text, redaction glyphs, CRLF offsets, empty and crossed styles, paragraph boundaries, line-mode restoration, multiline attributes, malformed directives and excessive nesting. Integration tests exercise seven independent errors in one invocation, strict warning counts, image symlinks, invalid file content, excluded syntax and the separation between tree and validation.

Selected-profile style coverage and resolution, partial selection, typography and statistics belong to Task 05. No exporter, renderer or artifact checks apply to this milestone. No private references were used.
