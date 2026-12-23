# GUI-11 integration and performance

Tested on 2026-12-23 against compiler commit `47fab314ea40` with the GUI changes in this milestone. The [assigned scope](../../tasks/gui/11_INTEGRATION.md) includes the approved [public novel](../../../../examples/wanderers-journal-2). All edits and exports used disposable copies. No private manuscript, generated book or output artifact was added.

## Memory and larger books

Opening 60 registered scenes retained 983,039 KiB of byte-array capacity for 658,459 source bytes. Qt reserved space for the requested read length, previously the 8 MiB limit plus one for every scene. The [reader](../../../../gui/src/project/files.cpp) now requests the checked file size plus one. It still rejects oversized files, short reads, growth and changed file stamps. The five-byte regression case retained 16,777,200 bytes before the fix and now stays below 4 KiB with either an 8 or 64 MiB limit.

A local offscreen probe loaded all scenes into one Documents instance, bound each in turn, switched modes and processed events. At scene 60 the summed source capacity fell to **923 KiB**. Resident memory from Linux VmRSS fell from 289,360 to 37,508 KiB. After two more passes it was still 37,508 KiB in the fixed run. Capacity measures reserved array space. Resident memory includes Qt, the allocator and the active editor.

For planning, 113,515 scene words at this book's 5.80 UTF-8 bytes per word imply about 2.9 MB for 500,000 words or 8.7 MB for 1.5 million across open buffers. At the observed capacity ratio of 1.44, the latter could reserve about 12.5 MB, plus a similar amount if every saved version differs. Allow separately for history (default budget about 256 MiB), file metadata, active scene layout, preview, images, search results and temporary copies. Per-character mapping and Qt layout depend particularly on the largest scene. The editor keeps one active projection across scene switches. These estimates do not establish peak RAM or latency at either target size.

## Measurements

Individual release runs on virtual displays. Each test ran in a fresh process. Peak RSS is Linux getrusage for the GUI test process including its platform plugin. Timings are observations, with no speed threshold in the tests.

| Operation | Wayland 1× | Wayland 1.5× | X11 2× |
|---|---:|---:|---:|
| Styled 15,001-word scene through window exposure, including fixture setup | 49 ms | 48 ms | 21 ms |
| 40 key events near the beginning, processing events after each | 80 ms | 79 ms | 78 ms |
| Save one dirty scene | 4.37 ms | 4.04 ms | 4.02 ms |
| Peak RSS before / after typing, KiB | 28,732 / 117,532 | 28,760 / 117,952 | 29,980 / 61,708 |
| Read, compare and switch modes for 60 scenes without painting, excluding CLI startup | 101 ms | 101 ms | 99 ms |
| Peak RSS before / after comparison, KiB | 28,700 / 42,036 | 28,480 / 41,824 | 30,116 / 43,384 |
| Project search / replacement plan / apply to buffers | 35 / 42 / 2 ms | 34 / 41 / 2 ms | 34 / 40 / 2 ms |

The styled scene used 76,520 source bytes. After typing, visible UTF-16 occupied 153,086 bytes and the 80-byte mapping cells reserved 8,388,560 bytes. A fresh parse matched the edited projection and Undo restored the original source. The public novel's largest scene was 36,621 bytes. Search found 7,488 matches and changed 53 files in memory. Project Undo restored them. Apply time excludes writing changes to disk.

## Real builds

A local Qt harness opened a copy through Window, waited for the CLI tree (55 ms), opened File → Build and submitted destinations directly. It selected the first chapter of part one for critique. A 10 ms Qt timer sampled event processing while the build controls were locked.

| Export | Narrative scope | Elapsed | Timer callbacks | Longest gap |
|---|---|---:|---:|---:|
| Paperback PDF, 273 pages | 54 scenes | 5,191 ms | 504 | 41 ms |
| EPUB | 54 scenes | 3,209 ms | 314 | 26 ms |
| Critique ODT | 2 scenes, 3,637 words | 440 ms | 41 | 22 ms |

Full totals matched CLI stats at 112,356 narrative words, 1,159 back matter and 8 dedication. All compiler validators succeeded. Each delivered file matched its published artifact with `cmp`. Additional checks used `qpdf --check`, `pdfinfo` and `unzip -tq` on both archives. Recursive comparisons found no changes in sources, configuration or assets. Settings contained paths and display state. The only project-local GUI file was the versioned time counter. Native Save As and external readers still require manual review.

## Acceptance audit

The [matrix](../../../gui/TESTING.md) is covered by the following automated checks and prior milestone reviews. Desktop limitations follow below.

| ID | Evidence |
|---|---|
| G01 | [Window tests](../../../../gui/tests/window.cpp) exercise process ownership, duplicate opens, titles, recents and preferences. Activation depends on the compositor. |
| G02 | Virtual output switch, zoom and palette checks passed. Sitka Text was absent and DejaVu Serif was used. Physical displays and personal font preferences remain open. |
| G03 | [Browser](04-browser.md) checks cover manifest order, selection, **Other files**, images, size limits and repair mode. |
| G04 | [Structure](06-structure.md) covers reorder, moves, creation, names, flags, conversion, deletion and drag constraints. |
| G05 | Collision, link and path preflights plus injected write failure exercise rollback. A multi-file move can still be interrupted by process or machine failure. |
| G06 | [Editing](05-editing.md) and [semantic tests](../../../../gui/tests/semantic.cpp) verify strict decoding, byte round trips, hidden tags and plain source after paste. |
| G07 | Style boundaries, nested toggles, paragraph splits, escaping, blank lines and atomic images are covered by semantic tests. |
| G08 | Navigation, Enter on LF and CRLF, Unicode, synthetic input-method events and clipboard cases passed. Physical keyboard, IME and cross-application interaction remain manual. |
| G09 | Per-file history, grouping, budget eviction, redo, switching and undo to a saved version passed. Structure has no undo. |
| G10 | Autosave, external replacement, dirty conflicts, failed writes, close cancellation and explicit discard passed. No live filesystem was filled to force disk exhaustion. |
| G11 | [Search](08-search.md) checks visible and raw matches, scope, stale plans, escape handling, project undo and invalidation on later edits. |
| G12 | [Author tools](09-author-tools.md) exercise token-aware style edits, disabled scenes, usage restrictions and rollback. |
| G13 | Preview and directive tests exercise variant selection and invalid attributes. Preview remains approximate. |
| G14 | [Client](02-foundation.md) fixtures exercise framing, terminal events, malformed output, incompatible versions, process errors, cancellation and superseded requests. |
| G15 | [Build](10-build.md) tests cover selection, counts, diagnostics, staleness, cancellation and atomic delivery. A new real CLI test holds the output directory lock, verifies the old destination survives and retries successfully after unlock. |
| G16 | Local counts matched CLI stats across all 60 scenes. Selection, deduplication, inactive paths, Unicode, dirty revisions and stale responses have separate coverage. |
| G17 | [Structure tests](../../../../gui/tests/structure.cpp) follow +1 through save, parent disable/enable and rename of a disabled scene, then Undo to 0, Redo to +1, deletion to −2 and reopen to 0. Editing tests cover reload, discard and **Other files**. |
| G18 | [Editing tests](../../../../gui/tests/editing.cpp) cover idle time after requesting minimization, close and reopen, injected monotonic time, failed checkpoint retry and corrupt state. On Xvfb a starter project checkpointed at 120,306 ms. Its stats file survived forced termination byte for byte. Time after the last successful checkpoint can be lost. |
| G19 | Rust tests passed for enabled flags, inactive content, image resolution, whitespace diagnostics, strict warnings and existing exports. No CLI or schema changes. |
| G20 | Measurements and estimates above use one in-memory scene and the approved example. No large generated corpus. |

## Verification

Ubuntu 24.04 x86-64, GCC 13.3, Qt 6.4.2, toml++ 3.4.0, libunistring 1.1, Ninja 1.11.1, CMake 3.28.3, clang-format 18.1.3, Rust and Cargo 1.85.0, rustaaja-cli 0.1.0, Typst 0.15.1, EPUBCheck 5.2.1, qpdf 11.9.0. From the repository root with the [export dependencies](../../../../README.md#export-dependencies) installed, these checks passed (91 Rust tests, ten CTest targets repeated three times in release and all ten under ASan and UBSan).

```bash
cargo fmt --all -- --check
cargo clippy --locked --offline --all-targets -- -D warnings
cargo build --locked --offline
cargo test --locked --offline
clang-format --dry-run --Werror -style='{BasedOnStyle: LLVM, IndentWidth: 4, ColumnLimit: 100}' gui/src/*.cpp gui/src/{app,project}/*.{cpp,h} gui/tests/*.cpp
cmake -S gui -B target/gui11/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic -Werror"
cmake --build target/gui11/build -j 3
ctest --test-dir target/gui11/build --output-on-failure --repeat until-fail:3
cmake -S gui -B target/gui11/san -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer'
cmake --build target/gui11/san -j 3
UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir target/gui11/san --output-on-failure
QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=1.5 xvfb-run -a -s '-screen 0 1920x1400x24' ctest --test-dir target/gui11/build --output-on-failure --timeout 100
git diff --check
```

For timings run `target/gui11/build/semantic-test longScene`, `target/gui11/build/semantic-test comparison` and `target/gui11/build/search-test publicNovel` separately. The live checkpoint, resident memory sampling, display switch and timed export used temporary local probes. The corresponding automated regression tests are in [editing](../../../../gui/tests/editing.cpp), [semantic](../../../../gui/tests/semantic.cpp), [search](../../../../gui/tests/search.cpp) and [build](../../../../gui/tests/build.cpp).

### Virtual desktop results

All ten targets passed on Xvfb at 1.5× and on Weston 13 with an input seat, under both kiosk and desktop shells. The latter used an Xvfb screen of 3600×1800, Weston’s X11 backend with pixman and two 1080×800 logical outputs at scales 1 and 2. Inside each private compositor session the command was `QT_QPA_PLATFORM=wayland ctest --test-dir target/gui11/build --output-on-failure --timeout 100`. One concurrent run reported a temporarily unavailable Wayland connection during the semantic suite. Serial reruns passed.

A desktop-shell probe moved the same window to each output and entered full screen. The editor viewport measured 685×665 and 1370×1330 pixels respectively. Both used #90c890 on #000000 and returned to the original clean document after typing and undo.

The seatless Weston kiosk repeatedly crashed during window tests, including a trial without minimization. The seatless desktop shell exposed a separate Qt 6.4.2 fault in QWaylandInputDevice::textInput on synthetic key release. With the headless backend, desktop shell and `QT_IM_MODULE=compose RUSTAAJA_TEST_NO_SEAT=1`, all ten targets passed. The seatless flag bypasses some native clipboard and shortcut checks. The seated runs used neither override. No product workaround or minimization exclusion was retained.

## Author review

Please try a disposable copy of the novel on your usual Wayland desktop before approving [GUI-12](../../../gui/12_RELEASE.md).

1. Write continuously, split a paragraph with Enter, navigate wrapped lines and undo across scene switches. Check zoom, caret visibility and readability with your preferred font.
2. Try your keyboard layout, input method and clipboard with another application. Move the window between physical displays if available.
3. Save a chapter for critique through the native file chooser. Check it in your reader and inspect the full PDF and EPUB with your usual tools.
