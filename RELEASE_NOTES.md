# Rustaaja 1.2.0

## Changes since 1.1.0

- Paperback export automatically flattens transparent PNGs onto white using ImageMagick. Original files, EPUB and ODT retain transparency.

## 1.1.0 highlights

- Paperback PDF exports now accept colour illustrations alongside grayscale artwork. Existing projects and export profiles need no changes.
- PDF validation identifies the page if an image still has a transparency mask.
- The minimum image resolution still defaults to 300 ppi. PDF text and background styles still require grayscale colours. Project schema 1 and NDJSON protocol 1 are unchanged.

## 1.0.0 highlights

### Writing and navigation

- **Other files** now lists files and folders at the project root. Existing `other-files/` folders stay in place. Build output, Git metadata and private GUI settings stay hidden.
- The editor remembers zoom across restarts and keeps your choice of formatted or source view when switching scenes. Extra space above and below the text makes it easier to scroll near the document edges.
- Formatted mode turns typed straight quotes into English curly quotes and apostrophes. You can type a pair of quotes first and fill in the dialogue later.
- Paragraphs have a visual first-line indent. **Project → Manage styles** lets you control indentation for block styles and pick highlight colours and opacity. These settings leave manuscript text and exports unchanged.
- The **Image** toolbar button inserts an illustration at a paragraph boundary. It defaults to a full-page image.
- The status bar shows manuscript words, document or selection words, today's net change, cursor position and project open time. The daily count resets at local midnight. The manuscript total includes disabled and unregistered scenes.
- New projects ignore `.rustaaja-gui/stats.toml` in Git. Existing projects keep their current ignore rules.

### Spelling and proofreading

- Hunspell underlines unfamiliar words in formatted text. Learn a word or a name with its possessive, or ignore it until the window closes. Manage the dictionary under **File → Options → Proofreading**. Ctrl-click a spelling arrow to search across manuscript files.
- Run `rustaaja-cli proofread --deterministic` for repeated words, articles and punctuation, possessive style and quotation balance. This works in every build without a model.
- Optional local model checks support selected scenes, chapters and resumable overnight scans. The default overnight budget is 12 hours. Start scans explicitly from the CLI.
- **Project → Proofreading** opens saved model reports beside the editor. Select a finding to jump to the passage. Classify it as correct, false positive or intentional. Use **Correct findings only** for a correction pass, then resolve addressed findings without losing their classification.
- The experimental `proofread --reverify` command compares two reviewers against saved classifications. Automatic filtering stays off. Proofreading never edits the book or changes validation or exports.

### Crash diagnostics

Rustaaja opens pending reports at the next GUI startup. **Help → Crash diagnostics** shows local reports and source excerpts when available. You can copy a Markdown-formatted report and submit it manually. Rustaaja does not collect memory dumps or transmit reports.

### Building from source

Run `./test.sh` to build and test the CLI, desktop and Linux package together. Use `-DRUSTAAJA_LOCAL_PROOFREADING=OFF` with `build.sh` or `test.sh` to omit model checks and the saved-run browser. Live spelling and deterministic checks remain available.

## Install or upgrade

Extract the Linux x86-64 archive into a fresh directory. Keep the matching GUI, CLI and `debug/` directory together. Run `./rustaaja/start` to open the desktop or `./rustaaja/start /path/to/book` to open a project. Run `./rustaaja/bin/rustaaja-cli --help` for CLI options.

- The desktop uses system Qt 6 libraries, platform and image plugins, GNU libunistring and Hunspell. On Debian, install `libhunspell-1.7-0` and `hunspell-en-us` for the default US English dictionary. Install `binutils` for offline source lookup.
- Local model scans require a separately installed llama.cpp `llama-server`, a compatible GGUF model and `/usr/bin/curl` with Unix socket support. Writing, spelling and exporting need none of these.
- If you used development builds, older review decisions remain readable. The first classification writes private review format 2 and the first resolution writes format 3. Older clients reject unsupported review formats. The original scan stays intact.

## Export dependencies

Writing works without publishing tools. Install GNU sha256sum for all exports and put the following tools on PATH.

| Format | Additional dependencies |
| --- | --- |
| Paperback PDF | Typst 0.15.1+, qpdf 11.9.0+, Poppler 24.02.0+ (pdfinfo, pdffonts, pdfimages, pdftotext), project fonts and an ISBN-13 |
| EPUB 3 | Info-ZIP zip and unzip, Java (tested with OpenJDK 21), EPUBCheck 5.2.1+ |
| Editable ODT | Info-ZIP zip and unzip, xmllint and ODF 1.3 document and manifest schemas |

For ODT, set `ODF_SCHEMA_DIR` to the directory containing `document.rng` and `manifest.rng`. The default is `/opt/odf-1.3`. The source repository README gives installation instructions.

## Limitations

Keep backups. The editor saves automatically, and structural changes have no undo. Crash diagnostics cannot recover unsaved edits. Desktop behaviour such as window activation and fractional scaling depends on the compositor and Qt plugins. Model checks can miss errors or flag valid writing. Review each finding in context.

Rustaaja is distributed under the MIT license. The package includes LICENSE and THIRD_PARTY_NOTICES.txt under `share/licenses/rustaaja/`.
