# GUI-01 editor feasibility

**Accepted by the author** — use Qt 6 Widgets `QTextEdit` with a disposable display document and source-based undo. The [standalone experiment](../../../../gui/README.md#try-the-editor-experiment) demonstrates hidden markup and native justification. The compiler stays authoritative. This is a feasibility decision. The production editor and application foundation remain separate milestones.

![The sample in the running editor with nested highlights, verse, an image and a page break](01-editor.png)

The screenshot uses original sample prose and the installed DejaVu Serif fallback. Sitka Text was unavailable. The test binary uses the licensed public novel read-only. The interactive binary only edits its built-in sample.

## Why QTextEdit

In Qt 6.4.2, both widgets wrapped the same paragraph into 67 lines at 450 logical pixels. The [comparison test](../../../../gui/prototype/test.cpp) measured the horizontal cursor position after the last non-space character of every wrapped line except the final line. It checked the result of laying out text as well as the requested setting.

| Widget | Left aligned range in logical pixels | Justified range |
| --- | ---: | ---: |
| QTextEdit | 379.47–418.59 | 426–426 |
| QPlainTextEdit | 383.47–422.59 | 383.47–422.59 |

QTextEdit also supplies the text layout, native selection, scrolling, input method and accessibility interfaces. A QTextObjectInterface paints each labelled marker at one object position. Semantic highlights use block backgrounds, inline backgrounds, a secondary underline and a tooltip. The tags never change the prose face, weight or italic setting. Rich input, automatic formatting, drops and the widget's separate undo history are disabled.

## Editing evidence

- **G06.** The [projection](../../../../gui/prototype/projection.cpp) keeps source bytes and derives a UTF-16 document. Each visible UTF-16 unit points to its half-open source byte interval. Surrogate halves and protected multi-character escapes share their interval. CRLF occupies one displayed newline. A hidden opening tag maps to the following visible position. Qt grapheme boundaries guard edits and diagnostic jumps. Invalid UTF-8 is refused. Unsupported markup keeps raw editing available. All 60 active, registered [example](../../../../examples/wanderers-journal-2/README.md) scene files, totalling 658,459 bytes, survived formatted → raw → formatted switches without a byte change.
- **G07.** The [editing experiment](../../../../gui/prototype/editor.cpp) checks mixed selection toggles, removal in the middle, nesting, splitting at paragraphs, whitespace refusal, paragraph expansion, outside and inside insertion, empty span removal and atomic marker deletion. A selection matrix replaces text with a literal bracket at every legal pair of endpoints of a short nested Unicode fixture. It checks the resulting text, offsets and styles against a fresh projection, then undoes the change. A separate edited sample with artwork, nested styles, escaped brackets and a paragraph split passed the real CLI's strict validation in a disposable project.
- **G08.** Tests cover wrapped Home/End, Up/Down and preferred horizontal position, PageUp/Down, Ctrl+word movement, Shift selections, Ctrl+Delete, Ctrl+Up/Down by actual newline, resize, one Enter, combining marks, non-BMP characters, dead-key and IME event sequences. Clipboard tests exercise a balanced semantic fragment, literal text with HTML present, invalid custom MIME fallback and cut. A failed clipboard write leaves the selection intact.
- **G09.** Each [buffer](../../../../gui/prototype/editor.h) keeps UTF-8 source, saved bytes, revision and reversible byte deltas. Navigation ends typing groups. Undo to saved bytes clears dirty state. Switching buffers preserves independent histories. The tests exercise redo, stale revision refusal, coalescing, a configurable step cap and eviction of complete commands by estimated size. No structural edits enter history.

## G20 measurements

One release run in this container used 500 short paragraphs of 30 words each, generated in memory for a single scene. The test processed the published scenes individually. No large corpus is stored. The timings include Qt event processing and viewport repaint for the active synthetic scene. They do not measure display hardware latency.

| Metric in milliseconds | Wayland 1× | Wayland 1.5× | X11 2× |
| --- | ---: | ---: | ---: |
| Attach and display 15,000 words | 19.03 | 20.36 | 19.14 |
| Typing median / p95, 40 keys near start | 1.86 / 2.01 | 1.93 / 2.21 | 2.52 / 2.70 |
| Undo the group | 16.12 | 16.87 | 17.92 |
| Toggle justification | 13.82 | 14.12 | 14.72 |
| Count one literal in the projection | 0.049 | 0.054 | 0.041 |
| Atomic save median / max, nine writes | 3.82 / 7.07 | 4.62 / 7.42 | 5.08 / 8.95 |

On Wayland 1×, the example's largest scene was 36,621 bytes. Initial attachment and a document size query across all 60 scenes took 24.76 ms in aggregate, at most 1.35 ms per scene, excluding file I/O and window exposure. Disabling repeated layout while applying formats reduced the long scene's initial display from roughly 143 ms to 19 ms. Ordinary formatted typing edits the native range and shifts subsequent offsets in linear time. Complex edits, raw input, undo and mode changes currently rebuild the active projection. Production should use paragraph-local updates and compact runs.

The synthetic scene used 86,500 source bytes, 152,000 visible UTF-16 bytes and 6,920,000 bytes of cell capacity, excluding heap allocations behind shared strings and Qt layout storage. Wayland process peak RSS rose from 91,636 to 110,824 KiB over the benchmark. This high-water change includes Qt and compositor buffers. It cannot isolate per-document memory.

- At this text density 500,000 words take about 2.9 MB of raw bytes. One hundred 15,000-word buffers take about 8.65 MB raw, plus up to another 8.65 MB for independent saved copies. Keeping all 100 cell arrays would cost roughly 692 MB before layout. Keep only the active projection.
- Forty contiguous keystrokes used a 104-byte estimated history entry. Ten thousand independent one-byte insertions used 650,000 estimated bytes. This counts command objects and logical payload, excluding allocator overhead and spare capacity. Large pastes can dominate. The experiment caps each buffer separately. The planned 256 MiB budget across buffers needs a shared eviction policy in the application.
- Extrapolating the 1× median to 100 serial saves gives roughly 0.38 seconds on this filesystem. Storage, conflict checks and sync costs vary. The literal count is a local baseline. Project search, build responsiveness, save conflicts and multi-window scheduling remain application tests.

## Limits and desktop review

This prototype recognizes the sample inline tags `emphasis` and `strong`, block tags `epigraph` and `verse`, page breaks and a restricted full-page image syntax. The toolbar demonstrates one block command. Unsupported constructs and ambiguous cross-block edits require raw mode. Raw highlighting is lexical. The probe rejects unsupported control and document separator characters. A complete registry-driven grammar, directive properties, cross-project asset checks, full cursor affinity and all selection combinations still require implementation. Internal clipboard support is limited to inline fragments. The probe never persists rich text.

Qt Test delivered preedit, commit, replacement and dead-key events. The accessibility check located the text interface. Weston headless had no input seat, which exercised the protected Cut failure path. A second Weston run using the X11 backend under Xvfb supplied a seat. These runs cannot establish real IME candidate positioning, screen-reader behavior, clipboard exchange with another application or moving a window between different monitor scales. Review those on the author's desktop. The offscreen platform also reported an unsupported size-hint propagation operation during resize.

## Reproduction

The author accepted [CLI-04](cli-04-protocol.md) and approved this [experiment](../../tasks/gui/01_EDITOR_FEASIBILITY.md). Compiler revision `b5ce871c0ad090225fc677537e27729eec558b0a`, Ubuntu 24.04.5, GCC 13.2, Qt 6.4.2, CMake 3.28.3 and Ninja. From the repository root in the sandbox, build the CLI for the two integration checks, then configure the standalone [CMake project](../../../../gui/prototype/CMakeLists.txt).

```sh
cargo build --locked --offline
cmake -S gui/prototype -B target/gui01/build-dir -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build target/gui01/build-dir -j 3
QT_QPA_PLATFORM=offscreen ctest --test-dir target/gui01/build-dir -V
with-headless-wayland ctest --test-dir target/gui01/build-dir -V
QT_SCALE_FACTOR=1.5 with-headless-wayland ctest --test-dir target/gui01/build-dir -V
QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=2 xvfb-run -a ctest --test-dir target/gui01/build-dir -V
clang-format --dry-run --Werror -style='{BasedOnStyle: LLVM, IndentWidth: 4, ColumnLimit: 100}' gui/prototype/*.cpp gui/prototype/*.h
git diff --check
```

All four configurations and the additional seated Weston session reported 18 Qt Test passes including setup and teardown, zero failures and zero skips. The offscreen debug build also passed with AddressSanitizer and UndefinedBehaviorSanitizer. No compiler code changed.

```sh
cmake -S gui/prototype -B target/gui01/sanitize -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
cmake --build target/gui01/sanitize -j 2
QT_QPA_PLATFORM=offscreen UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir target/gui01/sanitize --output-on-failure
```

[GUI-02 application foundation and subprocess client](../../tasks/gui/02_FOUNDATION.md) was authorized after acceptance of this experiment.
