# Task 07 — Editable ODT

**Ready for author acceptance.** Task 06 was approved. Schema and NDJSON remain at version 1. No new dependencies or downloads were needed.

## Build and edit

```sh
cargo build --locked --offline
target/debug/novel --project examples/example-novel build odt --strict
target/debug/novel --project examples/example-novel build odt --chapters 1-2 --strict
```

The starter `odt` profile produces an editorial manuscript with A4 pages, 25 mm margins, 12 pt type, double spacing and no generated front matter. The example uses underline for emphasis. Edit a copy of the output to keep editorial changes across builds. The compiler does not import edits.

The optional contents index draws from the first two outline levels, following the [ODF 1.3 text index specification](https://docs.oasis-open.org/office/OpenDocument/v1.3/os/part3-schema/OpenDocument-v1.3-os-part3-schema.html). Enable it with `table_of_contents = true` in the ODT profile’s `[frontmatter]` table. Initial entries contain heading labels only. Writer 24.2.7.2 retained those entries on open. Use [Tools → Update → All Indexes and Tables](https://help.libreoffice.org/latest/en-US/text/swriter/guide/indices_toc.html) to generate actual page numbers or refresh after editing. Partial selections omit the index, generated front matter, rendered parts and back matter.

## Implementation decisions

- The [ODF 1.3 package standard](https://docs.oasis-open.org/office/OpenDocument/v1.3/os/part2-packages/OpenDocument-v1.3-os-part2-packages.html) specifies the first stored mimetype member without a ZIP extra field. ODT uses the same Info-ZIP staging, locking, selection fingerprinting, ownership, change checks and atomic artifact replacement as EPUB. XML escaping is shared. The validators remain format-specific.
- Each document has one master page and page layout. Named paragraph and character styles reuse the same resolved combinations within a role. Nested sizes resolve against their enclosing text size. Physical dimensions are converted to points for layout calculations. Book language and bibliographic metadata are included. Explicit font families come from the supplied font files via ttf-parser. No font files are embedded. W0503 warns that recipients need the fonts installed. Strict builds stop on this warning.
- Parts receive dedicated title pages. Native outline headings start chapters and named back matter. Opening full-page artwork follows the heading on its own page, with prose starting on the following page. Proportional as-character frames use the available text area, reserving 3 pt of vertical room for the line baseline. In-flow images respect requested widths within that area and captions remain editable. A repeated illustration uses one packaged image. Breaks, verse lines, spaces at style boundaries, Unicode, paragraph borders, vertical gaps and image separators use native ODF elements or properties.
- Before publication, the compiler checks the ZIP header, ordered members, archive integrity and member bytes. It runs xmllint with `--nonet --relaxng` against local ODF 1.3 schemas for content, styles, metadata and manifest. XPath checks cover manifest membership and media types, image paths, paragraph and text styles, fonts and page layout references. Missing schemas fail with E0602. Invalid artifacts fail with E0502. Only a successful publication emits an artifact event.
- LibreOffice is used for testing only. Real pagination varies by editor, fonts and version. The print PDF milestone remains separate. No private ODT or manuscript was accessed.

## Verification

Linux x86-64, Rust and Cargo 1.85.0, rustfmt 1.8.0, Clippy 0.1.85, Zip 3.0, UnZip 6.00, GNU sha256sum 9.4, libxml2 2.9.14, LibreOffice Writer 24.2.7.2 with the installed python3-uno bridge. EPUB regression tests use EPUBCheck 5.2.1.

| Check | Result |
|---|---|
| `cargo fmt --all -- --check` | Passed |
| `cargo clippy --locked --offline --all-targets -- -D warnings` | Passed |
| `cargo build --locked --offline` | Passed |
| `cargo test --locked --offline` | 60 passed, including six ODT and six EPUB tests |
| `git diff --check` | Passed |
| Full and chapters 1–2 strict builds | Passed with nine and three headings respectively |
| Independent `unzip -tqq` and four xmllint schema checks per output | Both archives and all eight XML documents passed |
| Repeat full build and SHA-256 comparison | Identical output, all 26 original example files unchanged |

The full `build/odt.odt` SHA-256 was `438396945b2960bb33bba02c992d6d07c245e6c0e615113780ba19090410a6a9`. The `build/odt-partial-4b9146f240d7a066.odt` SHA-256 was `be11a3d15ac6dfa690b8e288cfb73ecd862d5887f627f46c57c5e6009845d458`. The partial includes Chapter 1, Interlude and Chapter 2 — The Crossing.

The Writer test uses a disposable copy of the public example, all front matter enabled, a private user profile and a local UNO pipe. It opens the ODT, checks nine headings and two images, edits Interlude, updates the native index and checks nine numbered entries. It saves a separate ODT, opens that copy and verifies the updated entry and images. The original bytes remain unchanged. A separate disposable Writer layout check showed the Chapter 1 heading on page 9, illustration on page 10 and prose on page 11. The refreshed index listed the edited Interlude on page 13. These page numbers describe this fixture only. Writer issued a javaldx startup warning during the manual check. The UNO workflow completed successfully.

Fault tests changed a staged paragraph style reference, picture path, image media type and XML element. Each build failed before replacing the prior document. Missing schemas and strict font warnings also preserved the previous artifact. The first combined run had one EPUBCheck startup failure during concurrent JVM launches in the process-limited container. The test harness now serializes EPUB CLI invocations. The full rerun passed with the production checker requirements unchanged.
