# Using novel

Write one UTF-8 text file per scene. Arrange scenes in `structure.toml`, define markup tags in `markup.toml` and choose how each format renders them in `export-profiles/`. You can use any text editor.

## Linux installation

From the repository root, install the CLI with Rust and Cargo 1.85 or later, a C linker and GNU libunistring (`libunistring.so.5`). Linux project access uses `/proc/self/fd`.

```sh
cargo install --locked --path . --root "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
novel --version
```

Add `--offline` if the locked dependencies are cached. If you built the [standalone executable](../README.md) instead, you can use it directly or put `target/release` on PATH. The CLI needs additional [tools for exporting](#export-dependencies).

## Your first book

```sh
novel init my-book
cd my-book
```

Open `book.toml` and set your title, author and language. Write a paragraph in `manuscript/part-one/chapter-one/scene-one.txt`. The empty scene warning on creation is expected.

```sh
novel validate --strict
novel tree
novel stats --by-chapter
novel build epub
novel build odt
```

Open `build/epub.epub` or `build/odt.odt`. Save edits to a separate copy. Rebuilding replaces the generated files. For print, supply the ISBN and fonts in the [paperback profile](PDF_EXPORT.md) before running `novel build pdf` or `novel build all`.

## Working with an existing book

Run commands inside the project, or put `--project PATH` before the command. From the repository root, try the [illustrated novel](../examples/wanderers-journal-2/README.md).

```sh
novel --project examples/wanderers-journal-2 validate --all-export-profiles --strict
novel --project examples/wanderers-journal-2 build odt --chapters 1-2
novel --project examples/wanderers-journal-2 build all
```

Selections keep the original chapter numbers and write separate files. The compiler checks every registered scene, even for a selection. The example uses compact artwork and a named Writer font. Its expected warnings prevent strict builds of PDF and ODT. The [small example](../examples/example-novel/README.md) demonstrates custom tags, nested styles and excluded files.

## Export dependencies

Put the required commands on PATH. All builds use GNU `sha256sum`. The compiler uses local files and tools during export.

| Target | Tools |
| --- | --- |
| [EPUB](EPUB_EXPORT.md) | Info-ZIP `zip` and `unzip`, Java and the full EPUBCheck distribution with an `epubcheck` command |
| [ODT](ODT_EXPORT.md) | Info-ZIP `zip` and `unzip`, libxml2 `xmllint` and local ODF 1.3 Relax NG schemas named `document.rng` and `manifest.rng` in the absolute directory `$ODF_SCHEMA_DIR` (defaults to `/opt/odf-1.3`) |
| [PDF](PDF_EXPORT.md) | Typst, qpdf, Poppler and the fonts specified by your profile |

| Tool | Minimum release | Tested in the development container |
|---|---|---|
| Typst | 0.15.1 | 0.15.1 |
| qpdf | 11.9.0 | 11.9.0 |
| Poppler (`pdfinfo`, `pdffonts`, `pdfimages`, `pdftotext`) | 24.02.0 | 24.02.0 |
| EPUBCheck | 5.2.1 | 5.2.1 |

Newer releases pass the version check, including newer major versions. The compiler still validates each artifact. Use the same tool versions and fonts when comparing output bytes or pagination across hosts.

## Reference

- [CLI commands and exit codes](CLI_SPECIFICATION.md) · [NDJSON for client applications](NDJSON_PROTOCOL.md)
- [Project files and ordering](PROJECT_FORMAT.md) · [Scene markup](MARKUP_LANGUAGE.md) · [Styles and export profiles](STYLE_SYSTEM.md)
- [Compiler architecture and technical decisions](../architecture/README.md)

## Generated files and recovery

All selected outputs must pass validation before publication begins. Each file is replaced atomically. If a rename fails, check the reported paths for files already published. Use `--format ndjson` for structured results and check the final exit code.

`novel clean` checks the entire build directory and removes compiler-owned outputs and their manifest. Keep any edited copies outside `build/`. A missing directory needs no cleanup. Unknown entries, links or an invalid manifest block removal. Builds and cleanup use a nonblocking Linux directory lock. If busy, wait for the other command to exit. The OS releases the lock automatically. After an interruption, confirm all processes have stopped and inspect any leftover `.novel-stage-*` directories before moving them to safe storage outside the project. They can contain private text and assets. If the ownership manifest is damaged, move the entire build directory to a safe location outside the project before rebuilding.
