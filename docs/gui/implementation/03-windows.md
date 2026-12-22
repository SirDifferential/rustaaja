# GUI-03 native windows and local preferences

The author accepted GUI-02. [GUI-03](../../../tasks/gui/03_WINDOWS_THEME.md) is ready for G01 and G02 review. See the [build and usage instructions](../../../gui/README.md).

## Window and ownership

The first book occupies the startup window. Opening another launches a detached copy of the same executable with explicit arguments. Each process owns one native QMainWindow with a menu bar and resizable splitter. The title shows the canonical path and application name. The dirty indicator is tested via the window API until document buffers can supply it. The startup window only shows the application name.

The [session controller](../../../gui/src/app/session.cpp) claims an abstract Unix socket keyed by effective user and canonical root, including before CLI initialization. A failed claim never opens a second project window. A same-user connection requests activation. The owner asks the window system for focus and alerts the user. The initiating window or terminal reports an already-open project. The kernel releases the socket after process death. This covers one Linux user in one network namespace. Different machines, namespaces and bind-mount aliases are outside this guarantee.

Opening checks for regular book and structure files. Malformed TOML, an unsuccessful tree check or an unavailable compiler leave the project window open. The read-only browser belongs to GUI-04. New project runs CLI init and releases ownership on failure. Cancelling leaves any files already created for inspection.

About reports the configured version, build revision, running OS, architecture, Qt version and dependency notices. The repository declares no application license, so About says it is unspecified. The example book has its own license. Git is only consulted at configure time.

## Preferences

QSettings uses the local rustaaja configuration, normally `~/.config/rustaaja/rustaaja.conf`. Geometry and splitter state follow the last normally closed window. Options writes only changed preferences. An invalid value triggers a warning and a safe default. Defaults are automatic CLI discovery, 120 seconds between saves, 10,000 undo steps, 256 MiB undo budget, 14 pt Sitka Text, 32 px side margins, wrapping on and justification off. The editor preview uses a built-in typed palette and QSS. No theme file is required. The fallback sequence is DejaVu Serif, Liberation Serif and the system fixed font. A one-time notice identifies the fallback. No fonts are bundled.

The twelve most recent canonical roots live in `rustaaja.conf.recent.json` beside the preferences. A simultaneous-start test initially lost an entry when using a shared QSettings list. Updates now acquire a short QLockFile, read fresh JSON and commit via QSaveFile. Clear only resets that list. No project timer, autosave engine or undo history is active in this milestone.

## Verification

Ubuntu 24.04.5 x86-64, source base `68c6d5d92598`, rustaaja-cli 0.1.0, GCC 13.3.0, CMake 3.28.3, Ninja 1.11.1, Qt 6.4.2, toml++ 3.4.0 and clang-format 18.1.3. The previously built debug CLI and ODT dependencies were available. All final checks passed.

```bash
cmake -S gui -B target/gui03/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic -Werror"
cmake --build target/gui03/build -j 3
ctest --test-dir target/gui03/build --repeat until-fail:5 --output-on-failure
clang-format --dry-run --Werror -style='{BasedOnStyle: LLVM, IndentWidth: 4, ColumnLimit: 100}' \
  gui/src/*.cpp gui/src/app/*.{cpp,h} gui/tests/*.cpp
QT_QPA_PLATFORM=offscreen target/gui03/build/window-test
with-headless-wayland target/gui03/build/window-test
QT_SCALE_FACTOR=1.5 with-headless-wayland target/gui03/build/window-test
QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=2 xvfb-run -a target/gui03/build/window-test
QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=2 xvfb-run -a bash -ec \
  'for i in {1..25}; do target/gui03/build/window-test independent; done'
cmake -S gui -B target/gui03/san -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
cmake --build target/gui03/san -j 3
UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir target/gui03/san --output-on-failure
```

- All three CTest targets passed five release repetitions and the AddressSanitizer and UndefinedBehaviorSanitizer run. The [window suite](../../../gui/tests/window.cpp) passed eight cases plus setup and teardown across the listed platforms and nested Weston with an input seat. Tests isolate settings and use temporary books.
- All 25 extra simultaneous starts retained both roots. Tests checked alias blocking, delivery of the activation request, reacquisition after a forced exit, creation and cancellation, failure recovery, independent processes, active-window quit, title, dirty marker, settings, About and clear without deleting the project.
- Inspected the project and Options windows under Xvfb. Simulated mouse input opened the other public example from the recent list. Its process survived termination of the first window and refused another launch. The Options shortcut worked offscreen. With no keyboard focus the dialog test invokes the menu action directly.
- Sitka Text was absent. The preview used DejaVu Serif. Real desktop focus policy, native chooser appearance, installed Sitka and dragging between mixed-DPI monitors remain unverified. Separate scale factors were tested. The compiler did not change, so the Rust regression suite was outside this run.

Await author acceptance before [GUI-04](../../../tasks/gui/04_PROJECT_TREE.md).
