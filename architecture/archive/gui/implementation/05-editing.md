# GUI-05 raw editor, saves and project time

GUI-04 was accepted. [GUI-05](../../tasks/gui/05_DOCUMENT_BUFFERS.md) was accepted by the author for the raw portions of G08–10 and the project timer in G18. See [editing and saving](../../../../gui/README.md#edit-and-save) for usage.

## Source and history

One [QTextEdit](../../../../gui/src/app/rawedit.cpp) displays a single file. Native input, IME commits, selection, visual navigation and wrapping operate on the displayed text. Ctrl+Up and Ctrl+Down move between source blocks. Enter inserts one newline. Raw mode offers literal plain-text paste, basic tag and configuration highlighting, optional justification and a source line jump. Registered and excluded scene text, dedication, **Other files** and TOML are editable. Artwork and other assets are read-only. Unsupported schema versions disable writing.

The [document store](../../../../gui/src/project/documents.cpp) retains original bytes, a disk revision, current UTF-8 bytes, a revision counter, selection, scroll and independent undo and redo chains. Qt's own undo stack is disabled. Contiguous typing can coalesce within 1.2 seconds. Saved content is compared byte for byte, so undo or redo to the saved state clears the dirty marker. The history budget accounts for commands and payload sizes approximately. It removes complete operations while preserving usable chains. It excludes the source buffers and ordinary Qt allocation overhead.

CRLF occupies one Qt paragraph boundary and two source bytes. New typed line breaks use CRLF when the loaded file contains CRLF, otherwise LF. Untouched mixed endings, BOMs, nonbreaking spaces and Unicode sequences survive. The compiler remains free to reject a BOM in prose. Invalid UTF-8, lone CR, unsupported controls and Qt's reserved frame delimiters U+FDD0 and U+FDD1 cannot be edited. The text limit remains 8 MiB per file. Offset conversion and word counting can scan the active file. Only the visible file has a rich layout.

## Disk and conflicts

The [workspace](../../../../gui/src/app/workspace.cpp) watches project files and directories, debounces events for 180 ms, restores watches after replacements and checks the inventory every four seconds. A clean reload drops stale undo history. Dirty files remain in memory while the user chooses overwrite, reload, recreate, discard or cancel as applicable. Renames have no inferred identity. A cancelled conflict remains pending for a later save. Incomplete saves identify the failed paths and list any successful commits. A close failure defaults to returning to the editor.

The [writer](../../../../gui/src/project/files.cpp) checks exact bytes, file identity, mode and modification time. It uses directory-relative access, rejects links and special files, preserves ordinary permission bits, fsyncs a same-directory temporary file and rechecks the directory and target before atomic replacement. Explicit recreation requires an absent destination. There is still a narrow race between the final check and replacement by another program. Saves have per-file atomicity. No cross-file transaction, ACL or extended attribute preservation, recovery journal or power-loss durability guarantee is provided.

## Statistics

The [timer](../../../../gui/src/project/time.cpp) starts after opening a project. Linux monotonic elapsed time includes idle and minimized time and excludes system suspend. It checkpoints a nonnegative millisecond total in `.rustaaja-gui/stats.toml` every 120 seconds and on normal close. This interval is independent of text autosave. A failed write leaves the previous checkpoint intact and the next retry includes the accrued interval. Corrupt statistics remain untouched. Repair the file and reopen the book. A crash can lose time since the last checkpoint.

Local and selected counts use Qt word boundaries. Session change combines committed local differences with current unsaved differences for registered manuscript and back matter scenes and dedication. Discarding an edit removes its pending contribution. **Other files** and configuration do not contribute. The counts are approximate because the raw text still includes markup. Semantic counting and formatted editing belong to GUI-07. Structural changes belong to GUI-06.

## Verification

Ubuntu 24.04.5 x86-64, source base `64b57ab3105c`, rustaaja-cli 0.1.0, Qt 6.4.2, toml++ 3.4.0, GCC 13.3.0, CMake 3.28.3, Ninja 1.11.1 and clang-format 18.1.3. The debug CLI and ODT dependencies were already present. The following checks passed.

```bash
cmake -S gui -B target/gui05/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic -Werror"
cmake --build target/gui05/build -j 3
ctest --test-dir target/gui05/build --output-on-failure --repeat until-fail:3
clang-format --dry-run --Werror -style='{BasedOnStyle: LLVM, IndentWidth: 4, ColumnLimit: 100}' \
  gui/src/*.cpp gui/src/{app,project}/*.{cpp,h} gui/tests/*.cpp
QT_QPA_PLATFORM=offscreen target/gui05/build/editing-test
RUSTAAJA_TEST_NO_SEAT=1 with-headless-wayland target/gui05/build/editing-test
QT_SCALE_FACTOR=1.5 RUSTAAJA_TEST_NO_SEAT=1 with-headless-wayland target/gui05/build/editing-test
QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=2 xvfb-run -a target/gui05/build/editing-test
cmake -S gui -B target/gui05/san -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
cmake --build target/gui05/san -j 3
UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir target/gui05/san --output-on-failure
```

All five CTest targets passed three release repetitions and the sanitizer run. The [editing suite](../../../../gui/tests/editing.cpp) passed twelve cases plus setup and teardown in each display configuration.

- Verified native editing, IME commit, literal clipboard text, visual and source-line navigation, cursor and history retention across switches, undo limits and exact restoration after 60 mixed edits. Covered BOM, mixed CRLF and LF, emoji, combining marks, nonbreaking space and Unicode paragraph separators.
- Verified dirty-only saves, an injected failure after staging, partial success, permission preservation, external replacement between checks, atomic replacement watches, deletion and rename, cancel and reload prompts, one-second autosave, failed close and explicit discard. Injected time and checkpoint failure verified elapsed-time retry, reopen, corrupt statistics and link rejection.
- Initial headless Wayland runs exposed unavailable clipboard support and a shortcut routing issue without focus. The editor handles Save when Qt delivers it directly. The seatless test supplies MIME data directly. Nested Weston with a virtual input seat under Xvfb passed the complete clipboard run. Physical mixed-DPI displays, a real IME and cross-application clipboard interaction remain untested.
- In Xvfb, simulated keyboard and mouse input edited a disposable copy of the licensed novel. Ctrl+S saved a one-byte insertion. Undo and Quit restored all 14,069 original scene bytes and wrote the timer checkpoint. Repository examples were not edited.
- The Rust compiler was unchanged, so its full regression suite was outside this run.

The author approved [GUI-06](../../tasks/gui/06_STRUCTURE.md).
