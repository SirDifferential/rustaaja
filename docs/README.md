# Using novel

Write one UTF-8 text file per scene. Arrange scenes in `structure.toml`, define markup tags in `markup.toml` and choose how each format renders them in `export-profiles/`. You can use any text editor.

## Linux installation

From the repository root, install the CLI with Rust and Cargo 1.85 or later, a C linker and GNU libunistring (`libunistring.so.5`). Linux project access uses `/proc/self/fd`.

```sh
cargo install --locked --path . --root "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
novel --version
```

Add `--offline` if the locked dependencies are cached. If you built the [standalone executable](../README.md) instead, you can use it directly or put `target/release` on PATH. The CLI needs additional [tools for exporting](EXPORT_DEPENDENCIES.md).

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

Follow the [Linux installation guide for PDF, EPUB and ODT](EXPORT_DEPENDENCIES.md) for Debian packages, direct downloads, checksums and a full example build.

- [Paperback PDF](PDF_EXPORT.md) uses Typst, qpdf and Poppler.
- [EPUB](EPUB_EXPORT.md) uses Info-ZIP, Java and EPUBCheck.
- [Editable ODT](ODT_EXPORT.md) uses Info-ZIP, xmllint and local ODF 1.3 schemas.

## Reference

- [CLI commands and exit codes](CLI_SPECIFICATION.md) · [NDJSON for client applications](NDJSON_PROTOCOL.md)
- [Project files and ordering](PROJECT_FORMAT.md) · [Scene markup](MARKUP_LANGUAGE.md) · [Styles and export profiles](STYLE_SYSTEM.md)
- [Compiler architecture and technical decisions](../architecture/README.md)

## Generated files and recovery

All selected outputs must pass validation before publication begins. Each file is replaced atomically. If a rename fails, check the reported paths for files already published. Use `--format ndjson` for structured results and check the final exit code.

`novel clean` checks the entire build directory and removes compiler-owned outputs and their manifest. Keep any edited copies outside `build/`. A missing directory needs no cleanup. Unknown entries, links or an invalid manifest block removal. Builds and cleanup use a nonblocking Linux directory lock. If busy, wait for the other command to exit. The OS releases the lock automatically. After an interruption, confirm all processes have stopped and inspect any leftover `.novel-stage-*` directories before moving them to safe storage outside the project. They can contain private text and assets. If the ownership manifest is damaged, move the entire build directory to a safe location outside the project before rebuilding.
