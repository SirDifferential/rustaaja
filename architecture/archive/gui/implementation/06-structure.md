# GUI-06 structural editing

The author accepted GUI-05. [GUI-06](../../tasks/gui/06_STRUCTURE.md) was accepted by the author against [G04 and G05](../../../gui/TESTING.md). See [Organize a book](../../../../gui/README.md#organize-a-book) for controls.

## Decisions

The [window actions](../../../../gui/src/app/actions.cpp) save pending edits and take a fresh snapshot before asking for metadata or confirmation. A modal operation defers watcher processing. The [tree](../../../../gui/src/app/browser.cpp) supplies project paths and insertion points. Qt never moves or deletes model rows on its own. New items append. Dragging siblings preserves their original order.

The [planner](../../../../gui/src/project/structure.cpp) checks item kinds, names, flags, destination parents and collisions, including case-folded names. It refuses protected roots, blocked descendants and incomplete inventories. Reference checks search parsed configuration keys and strings and literal paths in prose, including disabled scenes. A matching prefix can conservatively block an unrelated asset. The GUI leaves reference changes to the author.

The [manifest writer](../../../../gui/src/project/manifest.cpp) uses toml++ source locations and formatting. Standard arrays of tables retain unmodified sections and values. Replaced arrays can move comments onto adjacent lines. Alternate table layouts may require formatting the whole manifest and collecting comments at the top. The result must parse to the intended typed values. Unknown structure fields block mutations. Raw source remains available for repair. Empty containers are allowed locally while the CLI enforces publishing requirements.

The [filesystem plan](../../../../gui/src/project/plan.cpp) checks project identity and inventory again after dialogs. Linux directory descriptors anchor traversal. Exclusive creation and no-replace renames protect existing files. Physical moves precede atomic manifest replacement. A failed operation reverses completed steps in reverse order. Previously saved text stays saved.

Deletion uses a unique temporary name in the original parent until commit. Permanent cleanup checks each confirmed entry individually, children first. Platform trash cannot guarantee those checks for a directory whose contents change. Unexpected files remain in place. Cleanup or rollback errors report paths and lock further structural changes until reopen. There is no crash journal or lock against concurrent external writers. After interruption inspect any `.rustaaja-delete-*` paths and the manifest before resuming.

Open documents retain their text history and cursor across moves. Deleted documents and superseded manifest history are retired. Local selection, open paths, expansion and watches refresh before an asynchronous CLI tree check. A failed check leaves editing available. No compiler, schema, example or protocol changes.

## Verification

Base `f886e76ef6c8`, Ubuntu 24.04 x86-64, GCC 13.3.0, Qt 6.4.2, toml++ 3.4.0, CMake 3.28.3, Ninja 1.11.1, clang-format 18.1.3 and rustaaja-cli 0.1.0.

```sh
cmake -S gui -B target/gui06/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic -Werror"
cmake --build target/gui06/build -j 3
ctest --test-dir target/gui06/build --output-on-failure --repeat until-fail:3
clang-format --dry-run --Werror -style='{BasedOnStyle: LLVM, IndentWidth: 4, ColumnLimit: 100}' \
  gui/src/*.cpp gui/src/{app,project}/*.{cpp,h} gui/tests/*.cpp
with-headless-wayland target/gui06/build/structure-test
QT_SCALE_FACTOR=1.5 with-headless-wayland target/gui06/build/structure-test
QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=2 xvfb-run -a target/gui06/build/structure-test
cmake -S gui -B target/gui06/san -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer'
cmake --build target/gui06/san -j 3
UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir target/gui06/san --output-on-failure
git diff --check
```

All six CTest targets passed three release repetitions and the sanitizer run. The [structure suite](../../../../gui/tests/structure.cpp) passed 14 cases plus setup and teardown offscreen, on both headless Weston scales, on nested Weston with an input seat and on Xvfb at 2×.

- Tested nested flags, title and separator changes, scene and chapter moves, moves to and from **Other files**, registration, blocked references, collision and stale revisions, symlinks, invalid structure, Unicode and alternate TOML layouts.
- Injected manifest failure after moves, creation and staged deletion. A competing file prevented rollback without being overwritten. A new unconfirmed descendant survived cleanup.
- Drove window dialogs for dirty scene save, folder rename, cursor and undo retention, chapter creation with a missing compiler, and canceled and confirmed deletion. Separate Xvfb pointer tests reordered one scene, reordered two selected siblings and moved both into another chapter in order.
- A real CLI project failed the tree check with an empty active chapter and passed after scene creation. A disposable copy of the public novel passed the CLI tree check after a scene rename. Renaming it back preserved the scene bytes.

Physical mixed-monitor and desktop file manager behavior remain unverified. The unchanged Rust suite and full publishing checks were outside this GUI milestone. The author approved [GUI-07](../../tasks/gui/07_SEMANTIC_EDITOR.md).
