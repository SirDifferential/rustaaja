# GUI-04 read-only project browser

GUI-03 was accepted. [GUI-04](../../tasks/gui/04_PROJECT_TREE.md) was accepted by the author. See the [desktop usage notes](../../../../gui/README.md#browse-a-book).

## Discovery and display

The [catalog](../../../../gui/src/project/catalog.cpp) parses book and structure data with toml++ and checks markup and export profile TOML syntax. The compiler remains responsible for complete schema, markup and export validation. Chapter numbering and headings match the profile-independent CLI tree. Export profiles can change the final presentation.

The [tree](../../../../gui/src/app/browser.cpp) shows dedication, manuscript, back matter, **Other files**, assets, configuration and profiles. Registered paths follow manifest order. Additional entries follow in case-sensitive QString order. The browser labels directly disabled, inherited disabled, unregistered, missing and blocked items. Git data, GUI metadata and root build outputs stay out of the browser.

If the structure cannot be read, the browser lists physical files as unverified. During a recheck it retains the last readable order and headings for surviving registrations. Broken TOML displays a local warning with location details where available. Raw source remains accessible even if the CLI check fails. No configuration is rewritten.

The splitter has one visible file at a time and no tabs. QSettings stores the expanded paths, selected paths, tree cursor, tree scroll position and current file under a key derived from the canonical project root. Multi-selection leaves the displayed file alone. **Check again** rescans disk and retries the CLI. Automatic external change handling belongs to GUI-05.

## Boundaries

- The [Linux reader](../../../../gui/src/project/files.cpp) resolves individual components relative to open directories. Only regular, singly linked files can be read. Directory entries use strict UTF-8. Invalid names produce warnings. Traversal stops with a warning at 128 nested directory levels.
- The [viewer](../../../../gui/src/app/preview.cpp) uses literal, read-only plain text. Qt may display CRLF as a single line break. It never writes the display representation back. Text and individual TOML files have an 8 MiB preview limit.
- File reads for preview are capped at 64 MiB. Only PNG and JPEG signatures select an image decoder. The viewer checks dimensions before decoding, rejects images over 32 million pixels and requests at most 4096 pixels per side for display. It preserves aspect ratio and leaves originals untouched. Unsupported or corrupt files keep their path and size visible. Limits apply to the GUI preview only.
- Local inventory, parsing and current-file decoding run synchronously. Very large folders or slow storage may pause the window. No editing, new metadata files, automatic watching, build or manuscript conversion was added.

## Verification

Ubuntu 24.04.5 x86-64, source base `df67adb3327c`, rustaaja-cli 0.1.0, GCC 13.3.0, Qt 6.4.2, toml++ 3.4.0, CMake 3.28.3, Ninja 1.11.1 and clang-format 18.1.3. The debug CLI and ODT dependencies from the [build instructions](../../../../gui/README.md#build-and-run) were available.

```bash
cmake -S gui -B target/gui04/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic -Werror"
cmake --build target/gui04/build -j 3
ctest --test-dir target/gui04/build --repeat until-fail:3 --output-on-failure
clang-format --dry-run --Werror -style='{BasedOnStyle: LLVM, IndentWidth: 4, ColumnLimit: 100}' \
  gui/src/*.cpp gui/src/{app,project}/*.{cpp,h} gui/tests/*.cpp
QT_QPA_PLATFORM=offscreen target/gui04/build/browser-test
with-headless-wayland target/gui04/build/browser-test
QT_SCALE_FACTOR=1.5 with-headless-wayland target/gui04/build/browser-test
QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=2 xvfb-run -a target/gui04/build/browser-test
cmake -S gui -B target/gui04/san -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
cmake --build target/gui04/san -j 3
UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir target/gui04/san --output-on-failure
```

All four CTest targets passed three release repetitions and the sanitizer run. The [browser suite](../../../../gui/tests/browser.cpp) passed seven cases plus setup and teardown on each listed platform and a nested Weston session with a virtual input seat.

- Compared every registered path in order, active state, stored enabled flag and non-scene heading against the real CLI on both repository examples.
- Covered malformed TOML, unsupported schema, absent and rejecting compilers, excluded files, missing scenes, invalid UTF-8 names and content, traversal, links, folder replacement and a FIFO.
- Checked single-file display, Ctrl and Shift selection, collapse, reopen, reload, stale headings, literal text, size labels, PNG and JPEG, corrupt and oversized files. The intentionally truncated PNG produces an expected libpng read error.
- Inspected prose and the cover of the licensed example under Xvfb. All 94 file paths and SHA-256 digests in that working copy matched before and after browsing.

Physical mixed-monitor testing remains outside this container. The Rust compiler was unchanged, so its full regression suite was outside this run. The author approved [GUI-05](../../tasks/gui/05_DOCUMENT_BUFFERS.md).
