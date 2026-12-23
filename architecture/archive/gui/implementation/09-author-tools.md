# GUI-09 styles, images and print preview

The author accepted GUI-08 and its follow-up. [GUI-09](../../tasks/gui/09_STYLES_PREVIEW.md) is ready for review against [G12 and G13](../../../gui/TESTING.md). See the [usage guide](../../../../gui/README.md#styles-images-and-print-preview).

## Editing decisions

The [style planner](../../../../gui/src/project/styles.cpp) reads the project registry, local highlight associations and every direct export profile. It checks tag names, kinds, whitespace, profile targets, table structure and kind conflicts. For ordinary TOML tables it edits the affected section and verifies the parsed result against the intended typed tree. Unusual layouts can require a full toml++ rewrite with a warning. Comments inside a rewritten section can be lost. The CLI remains responsible for complete profile, font, resource and export validation.

The [semantic parser](../../../../gui/src/project/projection.cpp) optionally collects byte positions of opening and closing names. The planner checks registered and disabled scenes, back matter, the dedication and unregistered manuscript text. It skips **Other files** and loose binary files. A malformed scene blocks unsafe refactoring. Rename applies replacements from the end of each buffer and reparses with the proposed registry. Deletion and kind changes require zero uses.

The [dialogs](../../../../gui/src/app/tools.cpp) present the paths, counts and history effects before committing. A dirty source that removed the last use can still need saving with the registry. The plan checks inventory, source revisions and disk contents, then writes staged bytes through the existing guarded file writer. The optional new colour file is last. Ordinary failures restore previous bytes in reverse order, update restored disk stamps and report any rollback failures. This is per-file atomicity without crash recovery. A successful rename clears histories on rewritten files and histories that could restore obsolete markup. Unrelated scene edits remain undoable.

[Image insertion](../../../../gui/src/project/art.cpp) decodes bounded local PNG or JPEG files and creates missing asset directories when importing. It copies at most 64 MiB with a 32 megapixel decode limit. Attributes pass through the same parser as scene text. The text operation creates one marker and undo step. Copied assets remain independent of text history.

## Approximate preview

The [preview](../../../../gui/src/app/printview.cpp) is created on first use and reused per window. It refreshes after a 250 ms pause and reads dirty buffers first. A temporary Qt document applies typed paragraph and text formats, including size, weight, italic, alignment, spacing, indentation and line height. Qt reads the declared local font family and uses an installed match when available. It warns on substitution. Overrides resolve once by the original image path. Whole pictures preserve their aspect ratio.

The preview omits pagination, crop simulation, running matter, precise font face selection, hyphenation and some style properties. It does not interpret HTML or run a typesetter. As with other explicit project mutations, style planning and writes are synchronous. Large or slow projects can delay the dialog.

## Verification

Base `12b306c16260`, Ubuntu 24.04 x86-64, GCC 13.3.0, Qt 6.4.2, toml++ 3.4.0, libunistring 1.1, CMake 3.28.3, Ninja 1.11.1, clang-format 18.1.3 and rustaaja-cli 0.1.0.

```sh
cmake -S gui -B target/gui09/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic -Werror"
cmake --build target/gui09/build -j 3
ctest --test-dir target/gui09/build --output-on-failure --repeat until-fail:3
clang-format --dry-run --Werror -style='{BasedOnStyle: LLVM, IndentWidth: 4, ColumnLimit: 100}' \
  gui/src/*.cpp gui/src/{app,project}/*.{cpp,h} gui/tests/*.cpp
with-headless-wayland target/gui09/build/tools-test
QT_SCALE_FACTOR=1.5 with-headless-wayland target/gui09/build/tools-test
QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=2 xvfb-run -a target/gui09/build/tools-test
cmake -S gui -B target/gui09/san -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer'
cmake --build target/gui09/san -j 3
UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir target/gui09/san --output-on-failure
git diff --check
```

All nine CTest targets passed three release repetitions and one AddressSanitizer and UndefinedBehaviorSanitizer run. The first sanitizer run exposed a browser regression from creating an extra text widget at startup. Lazy preview creation fixed it. The original browser test passes unchanged. The [author tool tests](../../../../gui/tests/tools.cpp) recorded 12 passes including setup and cleanup on seatless Weston at 1× and 1.5×, nested Weston with an input seat, and Xvfb at 2×. Formatting, warning and whitespace checks passed.

Tests exercised the dialogs, clickable disabled references, stale revisions, injected write failure with dirty buffer preservation, history invalidation, escapes, attribute literals, image copying, overwrite refusal, directive undo, profile override pixels, proportional display, paragraph styling and debounced refresh. A temporary copy of the public novel yielded 372 uses of `emphasis`. Renaming to `speech` with a custom highlight wrote 51 files. Adding an empty block definition to each profile and running `rustaaja-cli validate --all-export-profiles` succeeded. The public example remained unchanged.

Real desktop file chooser interaction and mixed physical displays remain unverified. No compiler or export format changed. Rust and full publishing suites were outside this GUI milestone.

The author accepted GUI-09 and the Enter-key fix and approved [GUI-10](../../tasks/gui/10_BUILD.md).
