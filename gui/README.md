# rustaaja GUI

The Linux desktop executable `rustaaja` opens each book in its own process. You can create a project, organize chapters and scenes, edit raw UTF-8 scenes, notes and configuration, and view artwork. **Changes save automatically**, including when you close the window. Use a copy of the example book if you want to experiment. The [editor experiment](#try-the-editor-experiment) runs separately.

## Build and run

Install the [CLI build dependencies](../README.md#build-and-run-on-linux), a C++20 compiler, CMake 3.22+, Ninja, Qt 6.4+ Widgets, Network and Test, and toml++ 3.4+. On Debian the additional development packages are `g++ cmake ninja-build qt6-base-dev libtomlplusplus-dev`. Use `qt6-wayland` for native Wayland sessions.

From the repository root run

```sh
cargo build --locked
cmake -S gui -B target/gui -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build target/gui -j 3
./target/gui/rustaaja --cli "$PWD/target/debug/rustaaja-cli" examples/wanderers-journal-2
```

Omit the project argument to choose a folder in the window. The optional `--cli` absolute path overrides the compiler location in **File → Options** for this session. With neither set, rustaaja looks beside its own executable and then on PATH.

## Use the desktop preview

- **New project** (`Ctrl+N`) initializes an empty folder using the CLI. You can also pass `--new DIRECTORY` at startup to create a folder in an existing parent.
- **Open project** (`Ctrl+O`) accepts a folder containing `book.toml` and `structure.toml`. Double-click a recent book or choose it from **File → Recent projects**. Clearing the list leaves your books in place.
- Opening a second book starts a separate window and process. If the same book is already open, rustaaja requests activation. Your compositor may require you to switch windows yourself. **Quit** closes only the current window.
- **Options** (`Ctrl+,`) lets you preview green or amber prose on black, choose a typeface and adjust size, margins, wrapping and justification. Sitka Text is preferred if installed. You can also change the autosave interval and undo limits. Display preferences never change export profiles.

See the [GUI-03 report](../docs/gui/implementation/03-windows.md) for settings storage and desktop checks.

## Browse a book

The tree shows published headings above real folder names. Hover for the project-relative path and status. Enabled chapters use the CLI’s profile-independent numbering. Disabled and unregistered items stay visible. Additional files follow the registered ones in each manuscript folder.

Click a file or press Enter to view it. Use Ctrl+click to select individual items or Shift+click for a range without switching the file on display. The window remembers the open file, selection and expanded folders locally. The window watches for external changes. **Check again** retries the disk and compiler checks.

Text opens as literal source, including markup. Assets stay read-only. PNG and JPEG images fit the available area. Unsupported files show their path, size and an explanation. If a configuration file is broken, open it in the tree to inspect the raw source. A missing compiler or failed check still allows local browsing. See the [GUI-04 report](../docs/gui/implementation/04-browser.md) for safety limits and verification.

## Organize a book

Select items in the tree and open **Project** or right-click. Changes save immediately. The editor saves pending text edits first. Resolve any conflicts before continuing.

- **New part** adds a folder under `manuscript/`. Select a part to add a chapter, then a chapter to add a scene. Scene names must end in `.txt`. New items appear last. The CLI reports empty active chapters until you add a scene. **New back matter chapter** creates a named, unnumbered chapter.
- **Rename** (F2) changes the name on disk. **Properties** changes published titles, chapter numbering or the separator after a scene.
- Drag items between siblings to reorder them or onto a compatible folder to move them. A group must share one parent and item type. Reordering leaves filenames alone. **Move or register** also lets you choose a destination from a list.
- **Remove from build** keeps files and settings in place. **Restore to build** changes only the selected items. A disabled ancestor still excludes its children.
- **New note** and **New notes folder** use the selected notes folder or create items under `notes/`. **Move to notes** physically moves the selection and removes its registration and published settings. To register a note or an excluded item, choose **Move or register** and the intended manuscript folder. Registering a folder leaves its contents unregistered.
- **Reveal in file manager** opens the folder. Update asset references before moving, renaming or deleting artwork or fonts.

**Delete from disk** (Delete with the tree focused) permanently removes the confirmed local files and folders, including descendants. Review the list before confirming. There is no trash or structural undo. Text undo follows moved scenes. Changes to the manifest through the tree clear the raw manifest's undo history.

Keep backups. Multi-file changes can be interrupted by a crash. If rollback or deletion cleanup fails, the window locks structural actions. Inspect the reported paths and reconcile files with `structure.toml` before reopening. See the [GUI-06 report](../docs/gui/implementation/06-structure.md).

## Edit and save

Click in the text to edit. Use **Ctrl+G** to jump to a source line. Home and End follow wrapped lines. Ctrl+Up and Ctrl+Down move between source lines. Paste inserts plain text, including any markup you paste. The editor accepts temporarily invalid markup and TOML, so check the saved project with the compiler before publishing.

**Ctrl+S** saves all changed files in the window. The title ends in an asterisk while any file has unsaved edits. Each file keeps its own cursor, scroll position and undo history as you switch between scenes. The defaults are 120 seconds between autosaves, 10,000 undo steps per file and approximately 256 MiB of undo data per project.

External changes reload clean files. For an unsaved file, choose whether to overwrite the changed file, reload from disk or cancel and keep editing. If the file disappeared, you can recreate it at the original path or discard the edits. Successful saves of other files remain in place. If a save fails during close, **Cancel** returns to the editor. **Close anyway** discards every remaining unsaved change. There is no crash recovery.

The status bar shows an approximate raw word count, the session change in registered prose and the project's total open time. Markup can affect these preliminary counts. The timer includes idle and minimized time. It writes `.rustaaja-gui/stats.toml` every two minutes and on normal close, even if you only read the book. Add `.rustaaja-gui/` to your project's ignore file to keep these statistics local. The application leaves ignore rules alone.

See the [GUI-05 report](../docs/gui/implementation/05-editing.md) for safety limits and verification.

## Test

The real compiler test creates a temporary project and exports an ODT. Install `zip`, `unzip`, `xmllint` and the [ODT schemas](../README.md#odt-schemas) and set `ODF_SCHEMA_DIR` before running

```sh
ctest --test-dir target/gui --output-on-failure
```

To test another compiler, add `-DRUSTAAJA_CLI=/absolute/path/to/rustaaja-cli` when configuring CMake. This changes only the test executable. The [GUI-02 report](../docs/gui/implementation/02-foundation.md) describes the client contract and checks.

Read the [repository instructions](../AGENTS.md), [GUI instructions](AGENTS.md) and [roadmap](../docs/gui/ROADMAP.md). Each milestone needs acceptance before the next one starts.

## Try the editor experiment

The [GUI-01 report](../docs/gui/implementation/01-editor.md) explains the widget choice, measurements and limits. This standalone experiment edits an in-memory sample. Closing it discards all edits. It has no project open or save action.

From the repository root with CMake, Ninja, a C++20 compiler and Qt 6.4 or newer with Widgets and Test installed, run the following commands.

```sh
cmake -S gui/prototype -B target/editor-probe -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build target/editor-probe -j 2
./target/editor-probe/editor-probe
```

Select a range spanning green and highlighted text, choose **Strong** twice and inspect **Raw**. Return to formatted mode and type a literal bracket. Try **Undo**, select a marker and press Delete. Resize the window and toggle **Justify** on a long paragraph. The report includes automated test instructions.

## Contracts
- [Architecture and UI](../docs/gui/DESIGN.md)
- [Project filesystem and saves](../docs/gui/PROJECT_EDITING.md)
- [Semantic editor](../docs/gui/EDITOR.md)
- [Search, styles, assets and preview](../docs/gui/AUTHOR_TOOLS.md)
- [Compiler integration and build](../docs/gui/CLI_CLIENT.md)
- [CLI amendments](../docs/gui/CLI_AMENDMENTS.md)
- [Statistics and preferences](../docs/gui/STATISTICS_SETTINGS.md)
- [Tests and acceptance](../docs/gui/TESTING.md)
- [Roadmap](../docs/gui/ROADMAP.md)
