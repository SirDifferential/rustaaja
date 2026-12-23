# GUI-08 find and replace

The author accepted GUI-07. [GUI-08](../../tasks/gui/08_SEARCH.md) is ready for review against [G11](../../../gui/TESTING.md). See the [usage guide](../../../../gui/README.md#find-and-replace).

## Search and edit decisions

The [dialog](../../../../gui/src/app/find.cpp) uses a local result list. Qt Concurrent scans snapshots and prepares changes. Changing the query or closing the dialog invalidates outstanding results. The browser supplies membership in saved project order, including disabled scenes. Open buffers supply unsaved text. Optional **Other files** and unregistered text use plain text rules. Project search requires a readable structure. It reports skipped files with reasons.

The [search engine](../../../../gui/src/project/search.cpp) uses GNU libunistring for Unicode case folding and the editor's word boundaries. Folded offsets map back to original UTF-16 ranges, including expansions such as ß to ss. Matches respect graphemes and protected source escapes. Search is literal and does not normalize the manuscript.

For visible prose, the engine reuses the editor projection. A match can span inline tags within a prose region. Replacement inherits the common styles. Direct substitutions preserve the surrounding bytes. Cross-tag edits rebuild the affected spans. The proposed bytes must parse and reproduce the expected visible text. Raw current-document replacement permits invalid syntax and reports parse status.

Project replacement requires confirmation of the affected paths and counts. Before editing, the GUI checks project files, markup definitions, buffer revisions, disk contents and combined undo capacity. Each changed document receives one source splice through the normal editor history. A failure during application reports completed and remaining paths. Normal autosave handles persistence. Search does not initiate a save.

## Verification

Base `1b64104379b8`, Ubuntu 24.04 x86-64, GCC 13.3.0, Qt 6.4.2, toml++ 3.4.0, libunistring 1.1, CMake 3.28.3, Ninja 1.11.1, clang-format 18.1.3 and rustaaja-cli 0.1.0.

```sh
cmake -S gui -B target/gui08/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic -Werror"
cmake --build target/gui08/build -j 3
ctest --test-dir target/gui08/build --output-on-failure --repeat until-fail:3
clang-format --dry-run --Werror -style='{BasedOnStyle: LLVM, IndentWidth: 4, ColumnLimit: 100}' \
  gui/src/*.cpp gui/src/{app,project}/*.{cpp,h} gui/tests/*.cpp
RUSTAAJA_TEST_NO_SEAT=1 with-headless-wayland target/gui08/build/search-test
QT_SCALE_FACTOR=1.5 RUSTAAJA_TEST_NO_SEAT=1 with-headless-wayland target/gui08/build/search-test
QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=2 xvfb-run -a target/gui08/build/search-test
cmake -S gui -B target/gui08/san -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer'
cmake --build target/gui08/san -j 3
UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir target/gui08/san --output-on-failure
git diff --check
```

All eight CTest targets passed three release repetitions and one AddressSanitizer and UndefinedBehaviorSanitizer run. Formatting and warning checks passed. The [search tests](../../../../gui/tests/search.cpp) recorded 14 passes per platform, including setup and cleanup. Seatless Weston could not deliver Ctrl+F on the first attempt. Those runs now trigger the menu actions. Nested Weston with a keyboard seat under Xvfb and X11 at 2× exercised both shortcuts. A separate Xvfb session exercised Ctrl+H and result display on a temporary starter project.

Coverage includes nested styles, Unicode, escaped brackets, raw mode, optional files, disabled scenes, skipped source inspection, preview cancellation, external changes during confirmation, stale revisions, undo limits and session deltas. A temporary text copy of the public novel yielded 7,488 whole-word matches for `the` across 53 affected documents out of 61 searched. Replacing with literal `[the]` and undoing once per file restored every buffer and a zero session delta. Release runs across the four display configurations took 39–46 ms for search, 41–42 ms for planning and 2–3 ms for checks and buffer changes. These local measurements exclude dialog rendering.

## Limits

Final disk checks and buffer changes run on the GUI thread. Slow storage can delay confirmation. Mixed physical displays and real desktop focus behavior remain unverified. The Rust suite and full publishing checks were outside this GUI milestone. No compiler, schema or public example changes were made.

The author accepted GUI-08 and its follow-up and approved [GUI-09](../../tasks/gui/09_STYLES_PREVIEW.md).

## Author follow-up on 2026-12-23

At base `65efc7d5b244`, the author requested editor zoom, folder-only part and chapter labels and one-click undo of a project replacement. See the [usage guide](../../../../gui/README.md#find-and-replace) and [history design](../../../README.md). Temporary zoom uses Qt's text layout in one-point steps from 4 to 144 points and accumulates partial wheel ticks. Published headings remain in tooltips.

Repeated the build, format, CTest, sanitizer and platform commands above with the same tool versions. All eight targets passed three release repetitions and one sanitizer run. All 16 search checks passed in each display configuration. One batch undo restored 7,488 replacements across 53 files in the temporary example and returned the session delta to zero. Tests also cover saving, navigation, undo after reopening the dialog, invalidation by one character in an unrelated text file, ordinary undo and redo, history eviction and external changes. The first test run needed a browser refresh after directly saving and a Ctrl release after a simulated wheel event. Both corrections are in the tests.

Ran `editing-test zoom` and `browser-test refresh` under headless Wayland and Xvfb at 2× with the commands above substituting those tests. Both passed on both platforms. Physical mouse and trackpad behavior remains untested. Compiler and publishing behavior were unchanged.
