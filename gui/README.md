# Rustaaja GUI

The Linux desktop executable `rustaaja` opens each book in its own process. You can create a project, organize chapters and scenes, write in formatted or raw mode, edit other files and configuration, view artwork and export EPUB, ODT or PDF. **Changes save automatically**, including when you close the window. Use a copy of the example book if you want to experiment.

## Build and run

For the GUI, CLI and deployable archive, run [the combined build](../README.md#linux). The following instructions build the GUI separately for development.

Install the [CLI build dependencies](../README.md#linux), a C++20 compiler, CMake 3.22+, Ninja, Qt 6.4+ Widgets, Network, Concurrent and Test, toml++ 3.4+, GNU libunistring headers, Hunspell 1.7+ and its US English dictionary. On Debian the additional development packages are `g++ cmake ninja-build qt6-base-dev libtomlplusplus-dev libunistring-dev pkg-config libhunspell-dev hunspell-en-us`. Use `qt6-wayland` for native Wayland sessions.

From the repository root run

```sh
cargo build --locked
cmake -S gui -B target/gui -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build target/gui -j 3
./target/gui/rustaaja --cli "$PWD/target/debug/rustaaja-cli" examples/wanderers-journal-2
```

Omit the project argument to choose a folder in the window. The optional `--cli` absolute path overrides the compiler location in **File → Options** for this session. With neither set, Rustaaja looks beside its own executable and then on PATH.

On KDE Wayland, the build places a local desktop entry and icon beside the executable so the taskbar can display the logo when you run directly from the build directory.

To install the GUI, desktop launcher and icon for your account, run `cmake --install target/gui --prefix "$HOME/.local"`. Make sure `$HOME/.local/bin` is on your desktop session’s PATH. Install `rustaaja-cli` alongside the GUI or select its absolute path in **File → Options**.

## Use the desktop preview

- **New project** (`Ctrl+N`) lets you type a path or use **Browse** to pick a parent folder and append a new name. Press **Create** to create the folder and initialize the book. The parent must exist. The new book opens with the cursor in its first scene, ready to type. You can also select an existing empty folder or pass `--new DIRECTORY` at startup.
- **Open project** (`Ctrl+O`) accepts a folder containing `book.toml` and `structure.toml`. Double-click a recent book or choose it from **File → Recent projects**. Clearing the list leaves your books in place.
- Opening a second book starts a separate window and process. If the same book is already open, Rustaaja requests activation. Your compositor may require you to switch windows yourself. **Quit** closes only the current window.
- **File → Options → Editor → Theme** (`Ctrl+,` opens Options) offers **Green on black** (default), **Amber on black**, **Light** and **Dark**. Light uses a warm off-white page. Dark pairs a black page with near-black panels and soft gray text. The sample previews your choice. You can also adjust the typeface, size, margins, wrapping and justification. The default font is Sitka Text. If unavailable, Rustaaja tries DejaVu Serif, Liberation Serif and then the system fixed-width font. You can also change the autosave interval and undo limits. Display preferences never change export profiles.

See the [GUI-03 report](../architecture/archive/gui/implementation/03-windows.md) for settings storage and desktop checks.

## Browse a book

**Other files** shows files and folders in the project root that have no separate entry in the tree. For example, `outline.md` appears directly under **Other files** and `notes/world.txt` appears inside **notes**. Existing `other-files/` folders appear like any other folder. Opening a project leaves these files where they are. Rustaaja hides the root `build/` directory, Git metadata and `.rustaaja-gui/`. You can edit plain text here and include it in project searches by checking **Other files**.

Parts, chapters and scenes initially use their folder or filename as the visual name. The tree can show the same visual name more than once. Custom names are stored by project-relative path in `.rustaaja-gui/names.toml`. Include that file when copying the book to keep the labels and saved registration settings. Active parts appear in amber, chapters in blue and scenes in the normal text color. Hover for the role, published heading, project-relative path and status. Enabled chapters use the CLI’s profile-independent numbering. Disabled and unregistered items stay visible. Additional files follow the registered ones in each manuscript folder.

Click a file or press Enter to view it. Use Ctrl+click to select individual items or Shift+click for a range without switching the file on display. The window remembers the open file, selection and expanded folders locally. The window watches for external changes. Choose **Project → Refresh project** to check for external edits and rerun the compiler’s tree check. While the check runs, the menu item changes to **Cancel project check**.

Assets stay read-only. PNG and JPEG images fit the available area. Unsupported files show their path, size and an explanation. If a configuration file is broken, open it in the tree to inspect the raw source. A missing compiler or failed check still allows local browsing. See the [GUI-04 report](../architecture/archive/gui/implementation/04-browser.md) for safety limits and verification.

## Organize a book

Right-click an item in the tree for creation, rename, delete, properties and file browser commands. The **Project** menu contains **Manage styles** and **Approximate print preview**. Changes save immediately. The editor saves pending text edits first. Resolve any conflicts before continuing.

- **New part** adds a folder under `manuscript/`. Select a part to add a chapter, then a chapter to add a scene. Scene names must end in `.txt`. New items appear last. The CLI reports empty active chapters until you add a scene. **New back matter chapter** creates a named, unnumbered chapter.
- Right-click and choose **Rename** (F2) to edit the name on disk and the visual name independently. Clear the visual name to use the current filename. For parts and chapters, **Properties** changes published titles and chapter numbering.
- To edit just the visual name, click an item, wait past the double-click interval and click its name again. Enter saves and Escape cancels. Double-clicking a scene opens it.
- New scenes use the default separator. Returning scenes recover their previous separator. To change it, right-click a registered scene and choose **Properties → Separator after**. Choose `default`, `none`, `rule`, `space` or `image`. Moving a registered scene between chapters preserves its separator.
- Drag items between siblings to reorder them or onto a compatible folder to move them. A group must share one parent and item type. Reordering leaves filenames alone. If a destination already has `scene.txt`, the incoming scene keeps its visual name and gets the first available filename such as `scene-2.txt`. Chapter folders work the same way.
- Drag a part, chapter or scene into **Other files** to take it out of the book immediately. The GUI remembers published titles, numbering, enabled flags, separators and descendant order. A drop on **Other files** moves the item to the project root. Drop it on a subfolder to put it there instead. If a filename is taken, the moved item gets a numbered suffix and keeps its visual name.
- Drop a folder onto **Manuscript** to make it a part, or onto a part to make it a chapter. Rustaaja asks for missing settings. A part with registered chapters or a chapter with registered scenes cannot change roles until you move those children out.
- **Registering or converting a folder also registers compatible contents.** Direct subfolders of a part become chapters. Direct UTF-8 `.txt` files in a chapter become scenes, including previously unregistered drafts. Keep private drafts outside those folders. Loose files under parts and nested folders under chapters stay unregistered. Saved descendants come first in their previous order, followed by new items in natural filename order (`2.txt` before `10.txt`). Newly discovered chapters are numbered.
- Drop a compatible text file onto a chapter to register it immediately. To exclude an item while retaining its registration, set `enabled = false` in `structure.toml`.
- **Open in file browser** opens the folder. Update asset references before moving, renaming or deleting artwork or fonts.

**Delete** (Delete with the tree focused) permanently removes the confirmed local files and folders, including descendants. Review the list before confirming. There is no trash or structural undo. Text undo follows moved scenes. Changes to the manifest through the tree clear the raw manifest's undo history.

Keep backups. Multi-file changes can be interrupted by a crash. If rollback or deletion cleanup fails, the window locks structural actions. Inspect the reported paths and reconcile files with `structure.toml` before reopening. See the [GUI-06 report](../architecture/archive/gui/implementation/06-structure.md).

## Edit and save

With the editor focused, press **Ctrl++** or **Ctrl+-** to zoom in or out. You can also hold **Ctrl** and scroll the mouse wheel over the text. Rustaaja remembers the last zoom level across documents, projects and restarts. Changing the font size in **Options** resets zoom to the new size.

Registered scenes and the dedication start in **formatted mode**. Each window remembers your choice of **Show source** or **Show formatted** when you switch documents. The colours show the project’s semantic styles. Hover over a highlight to see its enclosing styles. The editor keeps the same writing font throughout. Export profiles control the published appearance.

- Use the buttons beside **Style** on the left of the formatting toolbar for the starter styles available in your project. Hover over a button for its tag name. The **Style** menu includes every registered style, including custom ones. Inline styles work on selected text or the next typing at the cursor. Paragraph styles expand to whole paragraphs. Applying the same style to fully styled text removes it. **Ctrl+I** and **Ctrl+B** use `emphasis` and `strong` if defined as inline styles.
- The first line of every paragraph, including dialogue, starts one tab stop in. Wrapped lines return to the left margin. This is purely visual. Under **Project → Manage styles**, use **Indent in editor** to change the setting per style. Block styles such as verse start with indentation off. The innermost block controls the paragraph. Outside blocks, an inline style at the start of the paragraph can turn indentation off.
- In formatted mode, typing straight quotes produces English curly quotes (“…” and ‘…’) and apostrophes (don’t). Type `""` to create “”, then press **Left** to write inside the pair. A quote at the start of a new paragraph opens dialogue even if the previous paragraph had no closing quote. Rustaaja leaves pasted punctuation unchanged. Use **Show source** to type a literal straight quote or correct an ambiguous mark such as a leading apostrophe in ’90s.
- **Show source** reveals the exact markup. **Show formatted** returns to the prose view. If the editor cannot safely interpret a scene, it opens the source with a reason. Correct the source and retry. Files in **Other files**, configuration and unregistered files stay in source mode.
- In formatted mode, typing or pasting `[voice]` produces literal brackets. Copying formatted text within Rustaaja also carries its style information. If a destination lacks a style or referenced image, you can paste the available plain text instead. Images are never copied between projects automatically. In raw mode you can type or paste actual markup.
- Images and page breaks appear as labelled markers. Select a marker and press Delete to remove it, or use **Style → Directive properties** to edit the single directive. **Style → Insert page break** adds a break. Use raw mode for changes across incompatible block boundaries.
- **Ctrl+G** jumps to a source line. A hidden delimiter maps to nearby visible prose. Home and End follow wrapped lines. Ctrl+Up and Ctrl+Down move between actual lines. Hold Shift to extend the selection.

**Ctrl+S** saves all changed files in the window. The title ends in an asterisk while any file has unsaved edits. Each file keeps its own cursor, scroll position and undo history as you switch between scenes. The defaults are 120 seconds between autosaves, 10,000 undo steps per file and approximately 256 MiB of undo data per project.

External changes reload clean files. For an unsaved file, choose whether to overwrite the changed file, reload from disk or cancel and keep editing. If the file disappeared, you can recreate it at the original path or discard the edits. Successful saves of other files remain in place. If a save fails during close, **Cancel** returns to the editor. **Close anyway** discards every remaining unsaved change. There is no crash recovery.

The status bar shows three sets of project statistics.

- **Left** shows the manuscript total, including unsaved edits and every `.txt` file under `manuscript/`, even disabled or unregistered scenes. Dedication, back matter and Other files are outside this total. Tree selections and the Build dialog still use active scenes.
- **Center** shows the current document or selection and today's net word change in this project. The daily count resets at local midnight and resumes when you reopen the project on the same day. Writing in registered scenes (including disabled scenes and back matter) and the dedication counts. Undo, redo and deleting a registered scene affect the total. Formatting, moving files, external reloads and edits in Other files do not. Invalid markup can leave counts incomplete or approximate.
- **Right** shows the cursor position followed by total project open time, including idle and minimized time.
  In `14,11 [327] 4%`, the cursor is on source line 14, column 11 of the current view,
  4% through a 327-line file. Wrapping does not change the line or column.

Rustaaja saves open time and the daily change for saved edits in `.rustaaja-gui/stats.toml` every two minutes and on normal close. Keep this file local using `/.rustaaja-gui/stats.toml` in the project's `.gitignore`.

See the [GUI-05 report](../architecture/archive/gui/implementation/05-editing.md) for safety limits and verification.

## Spelling

In formatted `.txt` files, a red wavy underline marks words the selected dictionary doesn't recognize. The default is US English. Rustaaja checks nearby text as you scroll and waits until you finish typing a word or move the cursor. **Show source** hides the marks. Spelling checks leave the text and exports unchanged.

Click **Spelling ←** or **→** to select the previous or next misspelling from the cursor. The arrows wrap within the open file and leave the cursor in place if nothing is flagged.

Hold **Ctrl** and click **→** to find the next file with a spelling error and select its first finding. **Ctrl**-click **←** to search backward and select the last finding in the previous file with an error. The search skips clean files and wraps once in tree order through the dedication, registered scenes (including disabled scenes) and back matter. If no other file has an error, the editor stays where you were.

Right-click an underlined word to choose how to handle it. The menu shows the spelling each action will learn. For example, right-clicking `Nerguiin's` offers **Learn word Nerguiin's** and **Learn name Nerguiin**.

- **Ignore word** hides the word and its possessive until this project window closes.
- **Learn word** saves just the selected form in the project dictionary.
- **Learn name** accepts a base name or its English possessive. Choosing it on `Sul`, `Sul's` or `Sul’s` teaches both forms. It removes one trailing apostrophe or apostrophe plus *s* to find the base, keeping internal apostrophes. Names ending in *s* take a trailing apostrophe, which the checker already treats as a word boundary. Learning `Aurochs’` therefore adds only `Aurochs`.

Matching ignores capitalization and treats straight and curly apostrophes alike. Generated possessives use a straight apostrophe. The dictionary keeps the first spelling saved for each form, so both apostrophe styles can appear in the file. Hyphenated words are checked one component at a time. Each saved form is a separate entry you can remove independently.

With a project open, go to **File → Options → Proofreading** to choose an installed dictionary or use **Browse** to select either file from a matching UTF-8 Hunspell `.aff` and `.dic` pair. You can search the learned words, add words or names, remove selected entries or clear temporary ignores. To add the possessive of a previously learned word, enter its base form and click **Learn name**. Click **OK** to apply the changes. If a dictionary goes missing, select another one here or restore the files and use **Project → Refresh project**.

You can commit `.rustaaja-gui/dictionary.txt` and `.rustaaja-gui/proofreading.toml` with the book. They store the learned words and the chosen dictionary name. Custom file paths stay in local preferences. On another computer, install a dictionary with the same name or locate the pair again. Use **Project → Refresh project** after editing either project file outside Rustaaja.

## Review saved proofreading runs

With local proofreading enabled, choose **Project → Proofreading…**. This window can stay open beside the editor or on another monitor. Start or resume [model scans in the CLI](../docs/proofreading.md#overnight-mode). Reading results works offline without a model. Live spelling and deterministic checks do not create saved runs.

Choose a run from the list, newest first. **Refresh** reads the latest checkpoint. The list shows local start time and accumulated running time, excluding pauses. Older runs can appear as **Unlinked**. Check how many files match, then choose **Link to project…** once for that run. Use **All projects** to find a moved book or a run with no exact matches. Linking replaces any previous association.

If the scan ran in a container or another account, choose **Open…** and select the run's `report.json`. Use the path visible to the desktop. For example, if the container mounts your repository at `/work` and uses it as home, look under `.local/state/rustaaja/proofreading/` in that repository. On KDE, **Ctrl+H** shows hidden folders. The window shows how many files match the current book. **Refresh** rereads the selected report. **Local runs** returns to automatic discovery.

Opening a file preserves its original project link. Keep the report in its run ID folder to save decisions alongside it in `review.json`. A standalone copy outside that folder opens read-only. To delete a run, use the local run list in the account that owns it.

**Screening** counts required checks in the selected files. **Manuscript scanned** counts fully screened, unchanged files across the current manuscript, including disabled and unregistered text files. A chapter scan can finish at 100% screening while covering only a fraction of the book. Known files without prose, the dedication and back matter are separate. Pending verification can remain after screening finishes.

Select a part, chapter or scene to filter the list. Choose **All files** to clear the filter.

- **Yellow** means open findings. Click a finding to select its text in the editor. A question mark flags an uncertain result. After edits, Rustaaja selects a matching quote only if it occurs once. Otherwise it shows the original line and marks the finding stale.
- **Green** means screening and verification finished and no findings remain open.
- **Gray** means unscanned, incomplete, changed, missing or without text to check. Hover over the status for details.

Click a finding and record your decision. **Correct finding** means the reported error is real. **False positive** means the reported error is absent. **Intentional** means you chose the wording deliberately despite the irregularity. None of these buttons edits the book.

By default every row stays visible. The window selects the next unreviewed finding in the current branch, wrapping once. The run selector shows unreviewed and total counts. Older unlabelled decisions appear as **Previously reviewed**.

When you’re ready to make corrections, choose **All files** and check **Correct findings only**. The list and tree counts immediately show only confirmed issues that still need attention. You can narrow the list to a chapter or scene. **Refresh** rereads the report and keeps the filter on.

After editing an issue yourself, click **Resolve**. It leaves the **Correct finding** label intact, removes the row from the filtered list and selects another pending issue. It never edits the manuscript. Clear the filter to see every finding again. **Reopen** on a resolved issue returns it to the correction list. On any other reviewed issue, **Reopen** clears its classification. You can also change the classification directly.

Active runs are read-only. **Delete run…** permanently removes the selected run folder, including its report, review decisions and any other files inside. Check the confirmation before deleting.

## Styles, images and print preview

Use **Project → Manage styles** to create a tag or edit its name, kind and editor highlight. Choose **Block** for whole paragraphs. **Preserve lines** keeps single line breaks in a block such as verse. **Editor highlight** shows the current colour, including the theme default. Click **Choose…** to pick a colour visually or enter a hex value such as `#253044`. Adjust **Opacity** from 0% to 100% and check the preview. The default is 70%. **Default** restores the theme colour and default opacity. Save to apply the change. These settings live in `.rustaaja-gui/colors.toml` and affect only this project's editor.

For new tags the wizard offers to add an empty style to each export profile. Empty definitions inherit the surrounding typography. If you skip this, define the style before exporting text that uses it. Edit [export typography](../architecture/cli/STYLE_SYSTEM.md) in the profile TOML.

To rename a style, select it, edit **Tag name** and choose **Save**. Review the paths and use counts. Confirmation saves the listed files, including pending edits, and clears the listed undo histories. **Style changes cannot be undone.** Refactoring can reformat edited TOML sections and remove their comments. A tag in use cannot be deleted or switched between inline and block. Click a reference to open the source at the tag, including in disabled scenes.

In a formatted scene, click **Image** on the toolbar or choose **Style → Insert image** at a paragraph boundary. Choose a file from `assets/images/` or import a PNG or JPEG. The default layout is **Full page (fill and crop)**. Enter alt text or leave it blank for a decorative picture. In-flow images offer percentage width and a caption. Insert full-page images outside any styled block. Choose **Full page (fill and crop)** for artwork that extends through the PDF bleed. Choose **Full page (fit within margins)** for a map or diagram. Set its maximum width from 1% to 100%. PDF and ODT center the complete image on its own page. EPUB shows the complete image in its own document. Imports keep the original bytes and filename under `assets/images/`. A name collision stops the import. Undo removes the directive. A copied file remains even if the insertion point was unsuitable.

The **Preview** button after the style buttons and **Project → Approximate print preview** both open a read-only window that follows the current scene or dedication. Pick a PDF profile to preview styles and its image overrides while writing. The preview uses installed fonts and warns about substitutions. It shows whole images without print cropping. It cannot verify pagination, bleed, trim, headers, hyphenation or print readiness. Check the actual PDF before publishing.

## Find and replace

Press **Ctrl+F** to find literal text or **Ctrl+H** to replace it. A single line of selected text fills the search field. You can keep editing while the window is open. Use **Match case** or **Whole words** to narrow results. Press Enter in the search field for the next match, choose **Previous** to go back, or click a result to select it in the editor.

- **Current document** follows the editor view. Formatted search finds visible text across inline styles. Replacement text such as `[voice]` appears literally and inherits the styles shared by the match. Raw search includes the markup itself. Raw replacements can break the markup, so check the parse message afterward.
- **Entire project** searches the dedication and registered scenes in the saved structure, including disabled scenes and back matter. It uses visible prose even when viewing source. Select **Other files** or **Unregistered .txt** to include those files as plain text. Click a skipped result to inspect its source when readable.

Search includes unsaved edits. Select a match and choose **Replace** to change it. For all matches, use **Replace all** in the current document or **Preview all…** in the project. Review the file paths, counts and skipped files before confirming. If the results have gone stale, search again.

To reverse the last project-wide Replace all, open **Ctrl+H** and click **Undo project replacement**. You can switch documents, close the dialog or save first. Even a single character typed in another file cancels this option. Undoing that character does not bring it back. Ordinary undo and redo also cancel it and still work per document.

The button needs the original undo entries and unchanged files on disk. A structural change clears the batch. Replacements and their reversal follow normal autosave rules.

## Validate and build

Open **File → Build** and choose a format and a matching profile from `export-profiles/`. Install the [export dependencies](../README.md#linux) for that format. **Validate** checks the entire active project against the selected profile. **Validate all profiles** broadens that check. **Strict** makes warnings stop validation or publication.

- Leave every scene checked for a full book with the profile’s front matter and back matter.
- Uncheck a part, chapter or scene to make a partial copy. Use **Partial even when all scenes are selected** for a narrative-only copy of the whole book. Partial builds keep chapter numbering and omit part headings, front matter, visible contents, back matter and cover. EPUB retains navigation.
- Only enabled narrative scenes appear. Each selected scene counts once. An incomplete word total means at least one source could not be counted. Selection is temporary and leaves the manuscript structure unchanged. An error in any active scene can block even a partial build.

Choose **Build…** and select a filename with the corresponding extension outside the project inputs and `build/`. Validation and building save pending edits first. If the structure changed, review the refreshed list and try again. Editing pauses while the compiler runs. **Cancel** stops the job. See **Log** for arguments, phases and compiler messages.

Double-click a diagnostic to open its source. Hidden markup opens in raw mode. In the project tree, red indicates an error and yellow a warning. Only successful whole-project validation marks clean active scenes green. Unchecked or stale results remain neutral. Editing inputs or changing validation options invalidates the previous result.

The compiler keeps its own output under `build/`. The GUI copies the verified artifact to the chosen destination. If copying fails, **Retry copy…** lets you choose another location while the original result is current. **Open saved copy** launches the system application for the file. Edit the saved ODT copy and leave the compiler’s output alone.

## Test

The compiler tests use temporary projects and export ODT and EPUB files. Install the [ODT and EPUB dependencies](../README.md#linux), including EPUBCheck, and set `ODF_SCHEMA_DIR` before running

```sh
ctest --test-dir target/gui --output-on-failure
```

See the [integration report](../architecture/archive/gui/implementation/11-integration.md) for measured typing, save and export times, the memory estimate and desktop checks. To repeat the measurements in separate processes, run

```sh
target/gui/semantic-test longScene
target/gui/semantic-test comparison
target/gui/search-test publicNovel
```

For [live spelling measurements and test limitations](../architecture/tasks/proofreading/04_SPELLING_ACCEPTANCE.md), use a Release build with testing enabled. The benchmark runs in a temporary project and is excluded from normal builds. Check that the output says `Live spelling true` before interpreting the timings.

```sh
cmake --build target/gui --target spelling-benchmark dictionary-test
QT_QPA_PLATFORM=offscreen target/gui/spelling-benchmark
target/gui/dictionary-test workerCache
```

To test another compiler, add `-DRUSTAAJA_CLI=/absolute/path/to/rustaaja-cli` when configuring CMake. This changes only the test executable. The [GUI-02 report](../architecture/archive/gui/implementation/02-foundation.md) describes the client contract and checks.

Read the [repository instructions](../AGENTS.md) and [GUI instructions](AGENTS.md). Each milestone needs acceptance before the next one starts.

## Contracts
- [Architecture and UI](../architecture/gui/DESIGN.md)
- [Project filesystem and saves](../architecture/gui/PROJECT_EDITING.md)
- [Semantic editor](../architecture/gui/EDITOR.md)
- [Search, styles, assets and preview](../architecture/gui/AUTHOR_TOOLS.md)
- [Compiler integration and build](../architecture/gui/CLI_CLIENT.md)
- [CLI specification](../architecture/cli/CLI_SPECIFICATION.md)
- [Statistics and preferences](../architecture/gui/STATISTICS_SETTINGS.md)
- [Tests and acceptance](../architecture/gui/TESTING.md)
- [Implementation reports](../architecture/archive/gui/implementation/)
