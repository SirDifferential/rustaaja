# Novel compiler — implementation specification

A Linux-first Rust CLI for authoring novels in UTF-8 plain text and compiling EPUB 3, editable ODT and production print PDF. The [Rust foundation](docs/implementation/02-foundation.md), [project format](docs/implementation/03-project-format.md), [markup parser](docs/implementation/04-markup.md), [document compiler](docs/implementation/05-compilation.md) and [EPUB exporter](docs/implementation/06-epub.md) are approved. [Task 07 — Editable ODT](docs/implementation/07-odt.md) is ready for review.

## Try the CLI

Use Rust 1.85, GNU libunistring (libunistring.so.5 on Linux) and the cached Cargo dependencies. Both exporters use Info-ZIP zip and unzip, plus sha256sum. EPUB requires EPUBCheck 5.2.1 with Java on PATH. ODT requires xmllint and local ODF 1.3 schemas `document.rng` and `manifest.rng` under `$ODF_SCHEMA_DIR` (default `/opt/odf-1.3`). The Writer integration test uses LibreOffice and python3-uno.

```sh
cargo build --locked --offline
target/debug/novel --project examples/example-novel tree
target/debug/novel --project examples/example-novel validate --all-export-profiles --strict
target/debug/novel --project examples/example-novel stats --by-chapter
target/debug/novel --project examples/example-novel build epub --strict
target/debug/novel --project examples/example-novel build epub --chapters 1-2
target/debug/novel --project examples/example-novel build odt --strict
target/debug/novel --project examples/example-novel build odt --chapters 1-2
```

Use `target/debug/novel init DIRECTORY` to create a project in an empty or new directory. Its paperback profile needs an ISBN and licensed fonts. Use `--format ndjson` for machine-readable output. Validation checks project structure, registered scenes, the optional dedication, referenced images and selected profile settings. An unregistered scene is listed as excluded and left unread. Use `tree` for a structural check without parsing scene text. Use `stats` for word totals, with optional `--by-chapter` or `--by-scene` detail. The library exposes resolved documents through `novel::compiler::Source`.

`build epub` validates the complete active project and the selected profile, stages the EPUB and runs EPUBCheck before publication. The default profile writes `build/epub.epub`. A partial selection gets its own filename under `build/`. Keep the hidden ownership manifest with these outputs. The PDF, combined build and clean commands remain unavailable.

`build odt` writes an editable document to `build/odt.odt` after ZIP, schema and reference checks. Front matter defaults to off. To include a native contents index on full exports, set `table_of_contents = true` under `[frontmatter]` in the ODT profile. In LibreOffice Writer, use **Tools → Update → All Indexes and Tables** to populate page numbers and refresh edited headings. Save edits to a separate copy because rebuilding replaces compiler-owned outputs. Explicit fonts are referenced by family and need to be installed on the recipient’s machine.

## Start here

1. Read [AGENTS.md](AGENTS.md), [design](docs/DESIGN.md), [requirements](docs/REQUIREMENTS.md) and [implementation plan](docs/IMPLEMENTATION_PLAN.md).
2. Assign Codex [Task 00](tasks/00_REFERENCE_MANUSCRIPT.md). **No application implementation may begin until the author supplies the private Scrivener project and existing EPUB, Codex investigates them, and the author approves the findings and any design amendments.**
3. Assign one milestone at a time, using its task file. Keep decisions and test evidence in the software repository, without private manuscript data.
4. Use the [example novel](examples/example-novel/README.md) to understand the planned format. It is not a converted private novel.

## Document map

| Contract | File |
|---|---|
| Architecture and invariants | [DESIGN](docs/DESIGN.md) |
| Scope and acceptance | [REQUIREMENTS](docs/REQUIREMENTS.md) |
| Files, ordering, defaults and TOML | [PROJECT_FORMAT](docs/PROJECT_FORMAT.md) |
| Grammar and diagnostics | [MARKUP_LANGUAGE](docs/MARKUP_LANGUAGE.md) |
| Typed presentation settings | [STYLE_SYSTEM](docs/STYLE_SYSTEM.md) |
| Compiler phases and selection | [DOCUMENT_MODEL](docs/DOCUMENT_MODEL.md) |
| Commands and status | [CLI_SPECIFICATION](docs/CLI_SPECIFICATION.md) |
| CLI integration protocol | [NDJSON_PROTOCOL](docs/NDJSON_PROTOCOL.md) |
| Backends | [EPUB](docs/EPUB_EXPORT.md), [ODT](docs/ODT_EXPORT.md), [PDF](docs/PDF_EXPORT.md) |
| Verification | [TESTING](docs/TESTING.md) |
| Milestones and gates | [IMPLEMENTATION_PLAN](docs/IMPLEMENTATION_PLAN.md) |
| Deferred scope | [FUTURE_WORK](docs/FUTURE_WORK.md) |

The contracts use version 1 during development. Specific contracts govern their own subject; report contradictions and seek author approval rather than inventing precedence. Tasks 00 and 01 are approved. See the [print decision](docs/implementation/01-feasibility.md).


## Original specification package checks

All six example TOML files were parsed, registered scene and asset paths checked, active tag nesting and export style coverage inspected, numbering/exclusion and illustrative ISBN checksum checked, local Markdown links resolved, and PNG file chunk checks performed. The sample assets are small and not intended for publication. The actual Rust compiler, validators and typesetting proof have not been implemented or executed; those are explicitly later tasks. Concrete engineering defaults not directly specified by the author are identified in DESIGN.md for review before coding.
