# PR-02 — Live spelling in the formatted editor

**Requires** PR-01. Read the [editor contract](../../gui/EDITOR.md).

- [x] Always check visible prose in the open formatted `.txt` editor. Exclude raw mode, configuration, previews, the tree and every other widget. Clear decorations on mode or document changes.
- [x] Use the semantic projection to map Unicode words to display ranges. Join words split by inline styles. Handle straight and curly apostrophes, contractions, possessives, hyphens, combining marks and non-BMP characters. Skip markup, directives, image metadata and numbers.
- [x] Own Hunspell in a background worker. Start with a 150 ms debounce. Prioritize visible paragraphs, recheck changed ranges and affected neighbors, and cache positive and negative results. Bound the queue and cache. Discard results from obsolete document, revision or dictionary generations.
- [x] Draw red wave underlines as temporary decorations. Avoid flicker while typing a word or composing with an input method. Recheck on completion or cursor departure.

## Acceptance

- [x] Test typing, paste, undo, redo, formatting, wrap, zoom, switching documents and stale replies. Verify highlights, nested style cues and selection remain usable.
- [x] Verify checks never change source bytes, undo history, dirty state, word counts or exports. Simulate a slow worker and confirm editing continues.

## Implementation record

The formatted editor passes visible projected paragraphs and nearby text to a dedicated Qt thread pool after 150 ms of inactivity. It allows one job per editor and coalesces later requests into a single refresh. Changing documents, modes, dictionaries or viewport contents invalidates pending results. A worker caches up to 8,192 case-sensitive verdicts. The cache and dictionary stay outside the book.

Previous and next spelling navigation share that worker. The first request checks the entire open projection in the background. Subsequent requests reuse the sorted ranges across scrolling, locate the nearest match beyond the selection and wrap once. Project words and ignores are checked at selection time. Edits, mode changes, dictionary switches and file switches invalidate the scan. Moving the cursor cancels a pending jump.

Ctrl-click searches the other prose files in tree order, wrapping once. A background worker checks one projection at a time using snapshots of dirty buffers, the markup registry, learned words and temporary ignores. It reads clean files directly through the project file API. Disabled scenes participate. Missing files, loose files, invalid projections and non-text assets are skipped. The browser only opens the first matching file, verifies its projected text and selects the first or last finding according to direction. An unsuccessful search leaves the original selection and scroll position intact. Another navigation request, an edit, a change of file or cursor, or a dictionary change cancels the pending jump.

The worker normalizes only the lookup key to NFC and maps curly apostrophes to straight ones. It returns offsets into the original UTF-16 projection. It checks hyphenated components individually and skips tokens containing numbers or exceeding 100 UTF-16 units. Qt extra selections carry the wave underlines. No spellcheck state enters the source, compiler, undo or export paths.

## Verification

### Single-row toolbar and cross-file navigation

After adding wraparound, all 13 suites passed again with the same offscreen command. `browser-test spellingFiles spellingFullCircle` passed under X11 and headless Wayland. The tests cover forward and reverse wrapping, filtered words, unsaved edits, skipped files, cancellation and keeping the original selection and scroll position when no other file has a match.

Qt 6.4.2, Hunspell 1.7.2 and CMake 3.28.3. All 13 suites passed with `QT_QPA_PLATFORM=offscreen ctest --test-dir target/pr05/root-OFF --output-on-failure`. The focused cases `browser-test spellingFiles`, `semantic-test formatBar spellingNavigation` and `tools-test dialogs` passed under both `QT_QPA_PLATFORM=xcb xvfb-run -a` and `with-headless-wayland`. Coverage includes unsaved text, tree selection, file boundaries and a 600-pixel editor. Clang-format 18 on changed lines and `git diff --check` passed. No manual KDE session or model inference was used.

### Initial live spelling implementation

- Ubuntu 24.04, GCC 13.3, CMake 3.28.3, Qt 6.4.2 and Hunspell 1.7.2. A fresh standalone GUI Release build with Ninja and the existing debug CLI passed all 11 suites under both `QT_QPA_PLATFORM=offscreen ctest --test-dir target/pr02 -j2 --output-on-failure` and `QT_QPA_PLATFORM=xcb xvfb-run -a ctest --test-dir target/pr02 -j2 --output-on-failure`.
- All six spelling tests passed under `with-headless-wayland target/pr02/semantic-test liveSpelling spellingFileScope spellingWhileEditing spellingScroll spellingWithoutWrapping spellingStaleReply`. The tests cover projected ranges, formatting, file scope, simulated IME input, typing, undo, horizontal and vertical scrolling, and switching scenes during a delayed lookup.
- Full Wayland CTest runs lost the Weston kiosk compositor. With the desktop shell, five suites crashed. The search navigation crash also reproduced with the pre-PR-02 test binary. Real desktop and IME behavior remain unverified.
- Clang-format 18 on the new spelling files, `cargo fmt --all -- --check`, `git diff --check` and `cmake/test-bundle.sh` with a manually staged GUI and existing CLI passed. Offline Cargo tests and Clippy were blocked by missing locked dependency `toml_writer`. No new combined CLI build or export artifact validation was performed. No compiler or export files changed.
