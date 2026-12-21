# Novel compiler

`novel` compiles UTF-8 scenes into reflowable EPUB 3, editable ODT and paperback PDF. Edit prose in a text editor, arrange parts and chapters in `structure.toml`, and choose presentation in separate export profiles. The CLI validates all active scenes even for a chapter selection.

**Release candidate under review.** [Task 09](docs/implementation/09-integration.md) is accepted. See the [Task 10 audit](docs/implementation/10-release.md) for tested versions, limitations and remaining decisions. Schema 1 and NDJSON 1 await final approval.

## Linux installation

Tested on Ubuntu 24.04 x86-64. The locally built executable uses glibc 2.39, libgcc and GNU libunistring (`libunistring.so.5`). Check the binary with `ldd` on your host. For a trusted binary distribution, run the following from the extracted directory.

```sh
install -Dm755 bin/novel "$HOME/.local/bin/novel"
export PATH="$HOME/.local/bin:$PATH"
novel --version
```

For a source installation, use Rust and Cargo 1.85, a C linker, libunistring and the dependencies in Cargo.lock. From the repository root, run `cargo install --locked --offline --path . --root "$HOME/.local"` with a populated Cargo cache. On a networked machine where dependency downloads are allowed, omit `--offline` to populate the cache. Neither installation includes external publishing tools.

| Operation | Additional requirements |
| --- | --- |
| All builds and ownership checks | GNU `sha256sum` |
| EPUB | Info-ZIP `zip` and `unzip`, Java and the complete EPUBCheck distribution with an `epubcheck` command |
| ODT | Info-ZIP `zip` and `unzip`, libxml2 `xmllint` and local ODF 1.3 Relax NG schemas named `document.rng` and `manifest.rng` in the absolute directory `$ODF_SCHEMA_DIR` (defaults to `/opt/odf-1.3`) |
| PDF | Typst, qpdf and the Poppler commands listed below, plus project fonts |
| Full source tests | All of the above, LibreOffice Writer and python3-uno available to `/usr/bin/python3` |

Put commands on PATH. Linux project access requires /proc/self/fd. The compiler does not fetch dependencies during builds. Check the [minimum versions](#publishing-tool-versions) before exporting.

## First project

```sh
novel init my-book
cd my-book
printf 'The last bell rang.\n' > manuscript/part-one/chapter-one/scene-one.txt
novel validate --strict
novel build epub
novel build odt
```

The starter scene is initially empty. Replace the sample title and author in `book.toml`. Complete the paperback profile with your fonts and ISBN before validating all profiles or building PDF.

## Try the CLI from source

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

`build epub` validates the complete active project and the selected profile, stages the EPUB and runs EPUBCheck before publication. The default profile writes `build/epub.epub`. A partial selection gets its own filename under `build/`. Keep the hidden ownership manifest with these outputs.

`build odt` writes an editable document to `build/odt.odt` after ZIP, schema and reference checks. Front matter defaults to off. To include a native contents index on full exports, set `table_of_contents = true` under `[frontmatter]` in the ODT profile. In LibreOffice Writer, use **Tools → Update → All Indexes and Tables** to populate page numbers and refresh edited headings. Save edits to a separate copy because rebuilding replaces compiler-owned outputs. Explicit fonts are referenced by family and need to be installed on the recipient’s machine.

`build pdf --strict` writes a paperback interior to `build/paperback.pdf` after typesetting and print checks. Put Typst, qpdf and the Poppler utilities on PATH. Supply the ISBN, font files and print-resolution grayscale artwork in your project. The small Lantern Archive example deliberately fails the full-page resolution check. Run `cargo test --locked --offline --test pdf` for disposable print-ready test inputs using the bundled EB Garamond fonts. See the [print report](docs/implementation/08-pdf.md) for measurements and limits.

### Publishing tool versions

| Tool | Minimum release | Tested in the development container |
|---|---|---|
| Typst | 0.15.1 | 0.15.1 |
| qpdf | 11.9.0 | 11.9.0 |
| Poppler (`pdfinfo`, `pdffonts`, `pdfimages`, `pdftotext`) | 24.02.0 | 24.02.0 |
| EPUBCheck | 5.2.1 | 5.2.1 |

Newer releases pass the version check, including newer major versions. The compiler still validates each artifact. Use the same tool versions and fonts when comparing output bytes or pagination across hosts.

## Full novel example

The [Wanderer’s Journal 2 example](examples/wanderers-journal-2/README.md) includes the full CC BY 4.0 text, cover and 13 interior images, plus EB Garamond under the OFL. Its synthetic ISBN and compact images are for demonstration. The paperback profile lowers `images.minimum_ppi` from 300 to 100 for this example. Six JPEGs produce resolution warnings. Full PDF and ODT builds share centered front matter and chapter opening spacing. Install the bundled EB Garamond fonts for Writer. Its ODT font reference produces `W0503`. Omit `--strict` for PDF, ODT and combined builds to allow publication. With the dependencies above installed, run

```sh
target/debug/novel --project examples/wanderers-journal-2 build pdf
target/debug/novel --project examples/wanderers-journal-2 build all
target/debug/novel --project examples/wanderers-journal-2 build odt --chapters 1-2
```

## Combined builds and cleanup

Run `novel build all --strict` from a prepared project to build the default EPUB, ODT and paperback profiles together. A selection such as `--chapters 1-3` applies to all three formats, including the print page minimum. Use `novel build odt --chapters 1-2` for a short critique copy. Test the combined workflow with `cargo test --locked --offline --test integration`.

All selected outputs must pass validation before publication begins. Each file is replaced atomically. If a rename fails, check the reported paths for files already published. Use `--format ndjson` for structured results and check the final exit code.

`novel clean` checks the entire build directory and removes compiler-owned outputs and their manifest. Keep any edited copies outside `build/`. A missing directory needs no cleanup. Unknown entries, links or an invalid manifest block removal. Builds and cleanup use a nonblocking Linux directory lock. If busy, wait for the other command to exit. The OS releases the lock automatically. After an interruption, confirm all processes have stopped and inspect any leftover `.novel-stage-*` directories before moving them to safe storage outside the project. They can contain private text and assets. See the [recovery notes](docs/implementation/09-integration.md#recovery).

## Development

Read [AGENTS.md](AGENTS.md), the [requirements](docs/REQUIREMENTS.md) and [implementation plan](docs/IMPLEMENTATION_PLAN.md) before changing contracts. The [small example](examples/example-novel/README.md) exercises the format and intentional validation cases.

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

The [reference findings](docs/implementation/00-findings.md) and [print decision](docs/implementation/01-feasibility.md) record the author’s early design choices. Keep private reference projects outside source distributions.
