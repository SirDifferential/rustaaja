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

The worker normalizes only the lookup key to NFC and maps curly apostrophes to straight ones. It returns offsets into the original UTF-16 projection. It checks hyphenated components individually and skips tokens containing numbers or exceeding 100 UTF-16 units. Qt extra selections carry the wave underlines. No spellcheck state enters the source, compiler, undo or export paths.

## Verification

- Ubuntu 24.04, GCC 13.3, CMake 3.28.3, Qt 6.4.2 and Hunspell 1.7.2. A fresh standalone GUI Release build with Ninja and the existing debug CLI passed all 11 suites under both `QT_QPA_PLATFORM=offscreen ctest --test-dir target/pr02 -j2 --output-on-failure` and `QT_QPA_PLATFORM=xcb xvfb-run -a ctest --test-dir target/pr02 -j2 --output-on-failure`.
- All six spelling tests passed under `with-headless-wayland target/pr02/semantic-test liveSpelling spellingFileScope spellingWhileEditing spellingScroll spellingWithoutWrapping spellingStaleReply`. The tests cover projected ranges, formatting, file scope, simulated IME input, typing, undo, horizontal and vertical scrolling, and switching scenes during a delayed lookup.
- Full Wayland CTest runs lost the Weston kiosk compositor. With the desktop shell, five suites crashed. The search navigation crash also reproduced with the pre-PR-02 test binary. Real desktop and IME behavior remain unverified.
- Clang-format 18 on the new spelling files, `cargo fmt --all -- --check`, `git diff --check` and `cmake/test-bundle.sh` with a manually staged GUI and existing CLI passed. Offline Cargo tests and Clippy were blocked by missing locked dependency `toml_writer`. No new combined CLI build or export artifact validation was performed. No compiler or export files changed.
