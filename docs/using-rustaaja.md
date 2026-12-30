# Using rustaaja

[GUI hotkeys](hotkeys.md) · [Desktop guide](../gui/README.md) · [Local proofreading](proofreading.md)

Write one UTF-8 text file per scene. Arrange scenes in `structure.toml`, define markup tags in `markup.toml` and choose how each format renders them in `export-profiles/`. You can use any text editor.

Start with the [Linux build instructions and export dependencies](../README.md#linux).

## Your first book

```sh
rustaaja-cli init my-book
cd my-book
```

Open `book.toml` and set your title, author and language. Write a paragraph in `manuscript/part-one/chapter-one/scene-one.txt`. The empty scene warning on creation is expected.

```sh
rustaaja-cli validate --strict
rustaaja-cli tree
rustaaja-cli stats --by-chapter
rustaaja-cli build epub
rustaaja-cli build odt
```

Open `build/epub.epub` or `build/odt.odt`. Save edits to a separate copy. Rebuilding replaces the generated files. For print, supply the ISBN and fonts in the [paperback profile](../architecture/cli/PDF_EXPORT.md) before running `rustaaja-cli build pdf` or `rustaaja-cli build all`.

## Working with an existing book

Run commands inside the project, or put `--project PATH` before the command. From the repository root, try the [illustrated novel](../examples/wanderers-journal-2/README.md).

```sh
rustaaja-cli --project examples/wanderers-journal-2 validate --all-export-profiles --strict
rustaaja-cli --project examples/wanderers-journal-2 build odt --chapters 1-2
rustaaja-cli --project examples/wanderers-journal-2 build all
```

Selections keep the original chapter numbers and write separate files. The compiler checks every registered path and parses every active scene, even for a selection. The example uses compact artwork and a named Writer font. Its expected warnings prevent strict builds of PDF and ODT. The [small example](../examples/example-novel/README.md) demonstrates custom tags, nested styles and excluded files.

Paperback PDFs support colour and grayscale illustrations. Rustaaja automatically blends transparent PNGs onto white for print. This requires ImageMagick (`magick` or `convert`). On Debian or Ubuntu, install it with `sudo apt install imagemagick`. The original file, EPUB and ODT keep their transparency. For a different print background, supply a prepared [PDF image override](../architecture/cli/STYLE_SYSTEM.md#image-overrides).

## Reference

- [Paperback PDF](../architecture/cli/PDF_EXPORT.md) · [EPUB](../architecture/cli/EPUB_EXPORT.md) · [Editable ODT](../architecture/cli/ODT_EXPORT.md)
- [CLI commands and exit codes](../architecture/cli/CLI_SPECIFICATION.md) · [NDJSON for client applications](../architecture/cli/NDJSON_PROTOCOL.md)
- [Project files and ordering](../architecture/cli/PROJECT_FORMAT.md) · [Scene markup](../architecture/cli/MARKUP_LANGUAGE.md) · [Styles and export profiles](../architecture/cli/STYLE_SYSTEM.md)
- [Compiler architecture and technical decisions](../architecture/README.md)

## Generated files and recovery

All selected outputs must pass validation before publication begins. Each file is replaced atomically. If a rename fails, check the reported paths for files already published. Use `--format ndjson` for structured results and check the final exit code.

`rustaaja-cli clean` checks the entire build directory and removes compiler-owned outputs and their manifest. Keep any edited copies outside `build/`. A missing directory needs no cleanup. Unknown entries, links or an invalid manifest block removal. Builds and cleanup use a nonblocking Linux directory lock. If busy, wait for the other command to exit. The OS releases the lock automatically. After an interruption, confirm all processes have stopped and inspect any leftover `.novel-stage-*` directories before moving them to safe storage outside the project. They can contain private text and assets. If the ownership manifest is damaged, move the entire build directory to a safe location outside the project before rebuilding.
