# Rustaaja 0.1.0

First Linux release of the Rustaaja desktop editor and companion CLI.

## Getting started

Extract the archive into a fresh directory. From that directory run `./rustaaja/start` to create or open a project. To open an existing book, pass the folder containing `book.toml` as the first argument. For terminal use, run `./rustaaja/bin/rustaaja-cli --help`.

Keep the extracted directory together. The launcher selects the included compiler. The x86-64 build was tested on Ubuntu 24.04 with Qt 6.4.2, toml++ 3.4 and GNU libunistring 5. Install compatible shared libraries, the Qt Wayland or X11 plugin and Qt image plugins on the destination machine.

## Writing and publishing

- Organize plain UTF-8 scenes into parts and chapters. Keep drafts in Other files. Edit formatted prose or the underlying markup.
- Search across the project, preview replacements and undo the batch before another edit. Track word counts and writing time.
- Define styles, insert illustrations and preview the current scene. Full-page artwork can fill the printed sheet or fit inside the margins.
- Export a whole book or a selection. The CLI validates output before publication. The approximate desktop preview cannot predict pagination, print quality or EPUB reader behavior.

Writing works without publishing tools. Install GNU sha256sum for all exports and put the following tools on PATH.

| Format | Additional dependencies |
| --- | --- |
| Paperback PDF | Typst 0.15.1+, qpdf 11.9.0+, Poppler 24.02.0+ (pdfinfo, pdffonts, pdfimages, pdftotext), project fonts and an ISBN-13 |
| EPUB 3 | Info-ZIP zip and unzip, Java (tested with OpenJDK 21), EPUBCheck 5.2.1+ |
| Editable ODT | Info-ZIP zip and unzip, xmllint and ODF 1.3 document and manifest schemas |

For ODT, set `ODF_SCHEMA_DIR` to the directory containing `document.rng` and `manifest.rng`. The default is `/opt/odf-1.3`. The source repository README gives installation instructions.

## Compatibility and limitations

- Use the matching 0.1.0 GUI and CLI. Project schema 1 and NDJSON protocol 1 remain independent. Future 0.x releases may change interfaces. There is no automatic project migration.
- Keep backups. The editor saves automatically. Renames, moves and deletion have no structural undo. A crash during a multi-file edit can require manual recovery. Avoid concurrent writers and simultaneous sync operations.
- The default green-on-black theme and writing font affect only the editor. If Sitka Text is unavailable, the editor tries DejaVu Serif, Liberation Serif and the system fixed-width font. No fonts or books are included.
- Wayland window activation, taskbar icons, input methods and fractional scaling depend on the desktop and installed plugins.
- Git and backups are managed externally. This release has no Scrivener or RTF importer, spellchecker or conditional prose.

Rustaaja is distributed under the MIT license. The extracted package contains LICENSE and THIRD_PARTY_NOTICES.txt under `share/licenses/rustaaja/`.

## Unreleased changes to proofreading review

The CLI command `proofread review classify RUN_ID TOKEN INDEX DECISION` replaces `proofread review resolve RUN_ID TOKEN INDEX`. Choose `correct`, `false-positive` or `intentional`. Rebuild the desktop and CLI together. Older decisions remain readable. After the first classification, older clients cannot open that run's version 2 review state. The original scan report, book schema and compiler protocol are unchanged.
