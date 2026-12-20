# Task 03 — Project format and structural validation

**Approved by the author to proceed to Task 04.** Task 02 was approved. This milestone implements schema 1 structural checks. There are no public contract changes.

## Working commands

- `novel init DIRECTORY` creates the six TOML files, an empty registered scene, manuscript, back matter and asset directories, and a build ignore rule. It reports W0101 and explains that paperback needs an ISBN and author-supplied fonts. It refuses to overwrite a populated directory. Files use exclusive creation with book.toml written last. An I/O failure can leave partial files for manual inspection.
- `novel tree` discovers book.toml from the requested directory or an ancestor. It checks metadata, the tag registry, manifest and registered paths without reading scene contents. It lists every structural node, including a single part. Structure::show_part_headings returns false for a lone part. Exporters will apply that rule to published headings and TOCs. Labels in the profile-independent tree use decimal numbering.
- `novel validate` adds active text UTF-8 and empty-scene checks. It reports empty chapters, counts and sorted exclusions. Excluded files are never parsed. NDJSON emits an excluded record and I0101 for each excluded path, counting it once. The validate phase identifies its scope as structure. Strict mode fails on warnings while preserving severity.
- `--export-profile NAME` and `--all-export-profiles` opt into typed settings and resource checks. The starter EPUB and ODT profiles pass. The incomplete starter PDF profile intentionally produces E0304 and E0303 until the author supplies an ISBN-13 and matching font files. Unselected profiles do not block structural validation.

## Decisions and limits

The author authorized fetching dependencies for this milestone. Cargo.lock records the versions. A new environment needs those crates in its Cargo cache in addition to the original Task 02 seed.

| Dependency | Use |
|---|---|
| toml 0.8.23 with serde 1.0.230 | Strict typed decoding, TOML local dates and syntax spans. A second table check rejects positional arrays accepted by Serde for named structs. |
| language-tags 0.3.2 | BCP 47 parsing and bundled registry validation without network access. |
| libc 0.2.192 | Linux no-follow, directory and nonblocking open flags. The filesystem boundary uses directory descriptors via /proc/self/fd and checks regular files and link counts. |
| imagesize 0.14.0 | Check PNG/JPEG identity and readable positive dimensions from content. This does not fully decode pixels or check print resolution. |
| ttf-parser 0.25.1 | Parse individual TTF/OTF faces and check declared bold/italic roles. Glyph coverage against rendered text belongs to later work. |

Physical length arithmetic uses checked base-10 integers in units of 1/127 pt. Unsupported precision produces an error. The loader does not change sources. Markup, inline image references and used-tag style coverage require the parser and later compiler stages. Stats, build and clean remain unavailable. No private references were used.

## Verification

Linux x86-64, Rust and Cargo 1.85.0, rustfmt 1.8.0 and Clippy 0.1.85. Ran cargo fetch with permission, then used the locked dependencies offline.

| Command | Result |
|---|---|
| `cargo fmt --all -- --check` | Passed |
| `cargo clippy --locked --offline --all-targets -- -D warnings` | Passed |
| `cargo test --locked --offline` | Passed 2 unit and 18 integration tests |
| `cargo build --locked --offline` | Passed |
| `target/debug/novel --project examples/example-novel tree --format ndjson` | 17 structural nodes, one excluded scene |
| `target/debug/novel --project examples/example-novel validate --all-export-profiles --strict` | Passed all three profiles, 3 parts, 5 narrative chapters, 1 back matter entry, 8 scenes and one informational exclusion |
| Sorted SHA-256 file lists before and after the two CLI runs, compared with cmp | All 26 example files unchanged |

Coverage includes init refusal, nested project discovery, strict metadata and registry checks, dates, duplicate and unknown keys, malformed arrays, ordered and numbered chapters, separator overrides, back matter, missing and aliased scenes, directory symlinks, invalid active UTF-8, excluded invalid text, profile isolation, invalid resource paths and NDJSON events. No EPUB, ODT or PDF generation occurs in this milestone, so artifact validators were skipped.
