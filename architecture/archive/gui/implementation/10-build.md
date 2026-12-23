# GUI-10 build and diagnostics

The author accepted GUI-09 and the cursor fix. [GUI-10](../../tasks/gui/10_BUILD.md) is ready for review against [G14–G16](../../../gui/TESTING.md). See the [usage guide](../../../../gui/README.md#validate-and-build).

## Compiler workflow

The [dialog](../../../../gui/src/app/build.cpp) loads the saved manifest in reading order. Enabled narrative scenes are the only selectable leaves. Qt derives each parent’s state from its children. The dialog counts visible words in a worker using unsaved buffers first. Checkbox changes reuse those counts. The default full build omits selectors. Partial builds pass a separate `--scene` and canonical path for each selected leaf. Validation has no selectors.

The window saves changes and checks readiness before launch. A changed structure or mismatched profile requires reviewing the selection again. The project is locked against editing through the compiler and copy phases. The existing [process client](02-foundation.md) owns NDJSON parsing, stderr limits, phase notifications, cancellation and terminal checks. Jobs run asynchronously with the configured compiler location. No schema, CLI options or exporter changes were required.

A saved inventory records file identities, sizes and modification and change times. The dialog checks the inventory during a job, at completion, before copy publication and on diagnostic navigation. Local edits, tree refreshes and changes in validation options invalidate previous results. Validation checks the whole active project. The [tree](../../../../gui/src/app/browser.cpp) aggregates errors before warnings, unknowns and finally positive status. A failed validation leaves silent scenes unknown. A successful build alone does not establish green scene status. Fileless messages stay in the dialog. Byte spans map to visible text where exact, with raw selection for hidden delimiters.

## Delivery

The [copy implementation](../../../../gui/src/project/delivery.cpp) checks the Save As extension and excludes project inputs, private metadata and compiler-owned output. The CLI client must return one successful artifact with the requested format, profile and partial flag. The dialog uses the actual reported name. It reopens ordinary single-link files through Linux directory descriptors and streams in 256 KiB chunks on a worker. It flushes the temporary file beside the destination, then rechecks the input generation, source, temporary file and confirmed destination before `renameat2`. New files use exclusive creation. Cancellation discards staging before publication. Retry rechecks the published original and allows a different destination.

This guards ordinary concurrent changes. There is no cross-process filesystem transaction or crash journal. The native chooser handles overwrite confirmation. Opening the saved copy is an explicit separate action.

## Verification

Base `475af05a57e2`, Ubuntu 24.04 x86-64, GCC 13.3.0, Qt 6.4.2, toml++ 3.4.0, libunistring 1.1, CMake 3.28.3, Ninja 1.11.1, clang-format 18.1.3, rustaaja-cli 0.1.0, EPUBCheck 5.2.1, Typst 0.15.1 and qpdf 11.9.0.

```sh
cmake -S gui -B target/gui10/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic -Werror"
cmake --build target/gui10/build -j 3
ctest --test-dir target/gui10/build --output-on-failure --repeat until-fail:3
clang-format --dry-run --Werror -style='{BasedOnStyle: LLVM, IndentWidth: 4, ColumnLimit: 100}' \
  gui/src/*.cpp gui/src/{app,project}/*.{cpp,h} gui/tests/*.cpp
with-headless-wayland target/gui10/build/build-test
QT_SCALE_FACTOR=1.5 with-headless-wayland target/gui10/build/build-test
QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=2 xvfb-run -a target/gui10/build/build-test
cmake -S gui -B target/gui10/san -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer'
cmake --build target/gui10/san -j 3
UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir target/gui10/san --output-on-failure
git diff --check
```

All ten CTest targets passed three release repetitions and one AddressSanitizer and UndefinedBehaviorSanitizer run. The [build tests](../../../../gui/tests/build.cpp) recorded ten passes including setup and cleanup on Weston at 1× and 1.5×, nested Weston with an input seat, and Xvfb at 2×. An X11 keyboard check also opened File → Build on an isolated starter project. Formatting and whitespace checks passed.

- The existing client tests cover protocol framing, separate logs, late failures and process containment. Dialog tests use a fake CLI to verify exact arguments, strict validation, cancellation, stale inputs, invalid artifacts and preservation of an existing destination. Delivery tests change the published file and destination between staging and commit and exercise cancellation and retry.
- The real CLI tests check warning navigation after a multibyte character, strict failure, unknown status, unsaved text, disabled scenes and an unselected active error. They inspect a partial critique ODT and partial and full EPUB contents, including cover metadata. An initial EPUB test exposed an empty selection when a custom profile had no default-named counterpart. The dialog now selects the first matching profile in that case.
- A separate headless Wayland harness opened a disposable copy of the public novel, selected PDF and submitted the paperback profile through the dialog. All 54 narrative scenes yielded 112,356 words, plus 1,159 back matter and 8 dedication words. These matched `rustaaja-cli stats --by-scene`. The 273-page PDF copy matched the reported artifact with `cmp` and passed `qpdf --check`. The public example was unchanged.

Native desktop Save As interaction, opening an external editor and physical mixed-display behavior remain unverified. The Rust suite was outside this GUI milestone. Tests used the existing real CLI and its export validators.

The author approved GUI-10 and authorized [GUI-11](../../tasks/gui/11_INTEGRATION.md).
