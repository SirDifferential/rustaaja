# GUI-07 semantic editing and word counts

The author accepted GUI-06. [GUI-07](../../tasks/gui/07_SEMANTIC_EDITOR.md) is ready for review against [G06–09 and the editor portions of G16–17](../../../gui/TESTING.md). See the [usage guide](../../../../gui/README.md#edit-and-save).

## Editing decisions

The [projection](../../../../gui/src/project/projection.cpp) implements the [accepted QTextEdit design](01-editor.md) using the project's own `markup.toml` registry. Source bytes remain authoritative. Visible UTF-16 units refer to half-open source intervals. Surrogate halves and protected escapes share an interval. Qt grapheme boundaries guard editing. Raw and formatted views share the document store, revisions and undo budget. Switching views does not serialize the display document.

The [editor](../../../../gui/src/app/semantic.cpp) highlights block and inline styles, underlines nested spans and paints labelled one-position objects. For ordinary typing it escapes literal input, shifts the affected offsets and changes the native text range. This is linear in the remaining display length. Complex changes rebuild the active projection. They require a matching source revision, valid markup and the exact expected visible result. A rejected operation keeps the source intact. The CLI remains authoritative for validation.

Formatted copy supplies visible plain text and a balanced version-1 JSON fragment in `application/x-rustaaja-semantic+json`. Paste checks the destination registry, fragment syntax, visible text, nesting and project-relative image availability. Only the plain representation is used for ordinary external paste. Missing styles and images prompt for plain fallback when text is available. The editor never imports artwork. The existing editor limits apply, including 8 MiB for text. Clipboard image checks use the viewer limits of 64 MiB and 32 megapixels.

## Statistics

The [document store](../../../../gui/src/project/documents.cpp) uses GNU libunistring word boundaries over decoded visible text and counts segments containing alphabetic or numeric scalars. This matches the Rust compiler's approach across its UTF-8 and Qt's UTF-16 representations. Adjacent style runs join before counting. Markers, attributes and headings contribute no prose.

Counts are cached per revision. The [tree](../../../../gui/src/app/browser.cpp) counts each effectively enabled registered leaf once, preferring dirty buffers. Qt Concurrent reads unopened selected scenes in batches of up to 16. The UI checks registry and disk revisions before caching results. Live editing never launches a compiler process per key. The build dialog and its separate full and partial totals belong to GUI-10.

Signed session changes combine saved local edits and the current unsaved difference. Save advances the baseline. Discard drops pending changes. External reloads establish a new baseline. A malformed edit retains its last known contribution until a valid revision permits reconciliation. An unknown original or deleted count can leave the session approximate. A new session starts at zero.

## Verification

Base `d9d44bf30a39`, Ubuntu 24.04 x86-64, GCC 13.3.0, Qt 6.4.2, toml++ 3.4.0, libunistring 1.1, CMake 3.28.3, Ninja 1.11.1, clang-format 18.1.3 and rustaaja-cli 0.1.0.

```sh
cmake -S gui -B target/gui07/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic -Werror"
cmake --build target/gui07/build -j 3
ctest --test-dir target/gui07/build --output-on-failure --repeat until-fail:3
clang-format --dry-run --Werror -style='{BasedOnStyle: LLVM, IndentWidth: 4, ColumnLimit: 100}' \
  gui/src/*.cpp gui/src/{app,project}/*.{cpp,h} gui/tests/*.cpp
RUSTAAJA_TEST_NO_SEAT=1 with-headless-wayland target/gui07/build/semantic-test
QT_SCALE_FACTOR=1.5 RUSTAAJA_TEST_NO_SEAT=1 with-headless-wayland target/gui07/build/semantic-test
QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=2 xvfb-run -a target/gui07/build/semantic-test
cmake -S gui -B target/gui07/san -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer'
cmake --build target/gui07/san -j 3
UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir target/gui07/san --output-on-failure
git diff --check
```

All seven CTest targets passed three release repetitions and the sanitizer run. The [semantic suite](../../../../gui/tests/semantic.cpp) passed 19 cases plus setup and teardown offscreen, on both headless Weston scales, on Xvfb at 2× and on a nested Weston compositor with an input seat. Seatless tests supplied MIME directly. The seated runs tested clipboard cut and undo.

- Compared all 60 active scene counts in the licensed public novel with real CLI `stats --by-scene` rows. All counts matched. Each formatted → raw → formatted round trip preserved source bytes. A separate Unicode fixture also matched.
- Exercised mixed styles, paragraph expansion, split removal, adjacent boundaries, cross-block copy, invalid fragments, image availability, markers, literal escapes, UTF-8 errors, CRLF, emoji, combining marks, IME preedit and replacement, accessibility text interface, cursor navigation and undo to a saved revision.
- Checked dirty and missing counts, ancestor deduplication, enabled flags, structural moves, deletion, external discard, session reset and stale edit refusal.
- A generated 15,001-word styled scene took 80–92 ms in total for 40 keys near the beginning, including event processing, across the final Wayland and X11 runs. These are local observations. No benchmark corpus is stored.

## Limits

Some edits crossing structural boundaries require raw mode. Unsupported display characters such as literal object replacement characters also require raw mode. Exact directive editing is available now. The image wizard and approximate preview belong to GUI-09. Real IME candidate positioning, screen-reader use, external clipboard exchange and mixed physical monitors still need a desktop session. The Rust suite and full publishing checks were outside this GUI milestone. No compiler, schema or public manuscript changes were made.

The author accepted GUI-07 and approved [GUI-08](../../tasks/gui/08_SEARCH.md).
