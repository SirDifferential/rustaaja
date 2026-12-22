# rustaaja GUI

The Linux desktop executable `rustaaja` currently checks a project folder with `rustaaja-cli tree` and shows how many registered scenes are enabled. It leaves project files untouched. The [editor experiment](#try-the-editor-experiment) runs separately.

## Build and run

Install the [CLI build dependencies](../README.md#build-and-run-on-linux), a C++20 compiler, CMake 3.22+, Ninja, Qt 6.4+ Widgets and Test, and toml++ 3.4+. On Debian the additional development packages are `g++ cmake ninja-build qt6-base-dev libtomlplusplus-dev`. Use `qt6-wayland` for native Wayland sessions.

From the repository root run

```sh
cargo build --locked
cmake -S gui -B target/gui -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build target/gui -j 3
./target/gui/rustaaja --cli "$PWD/target/debug/rustaaja-cli" examples/wanderers-journal-2
```

Omit the project argument to choose a folder in the window. Without `--cli`, the application looks for `rustaaja-cli` beside its own executable and then on PATH. Use an absolute path for an explicit override.

## Test

The real compiler test creates a temporary project and exports an ODT. Install `zip`, `unzip`, `xmllint` and the [ODT schemas](../README.md#odt-schemas) and set `ODF_SCHEMA_DIR` before running

```sh
ctest --test-dir target/gui --output-on-failure
```

To test another compiler, add `-DRUSTAAJA_CLI=/absolute/path/to/rustaaja-cli` when configuring CMake. This changes only the test executable. The [GUI-02 report](../docs/gui/implementation/02-foundation.md) describes the client contract and checks.

Read the [repository instructions](../AGENTS.md), [GUI instructions](AGENTS.md) and [roadmap](../docs/gui/ROADMAP.md). Each milestone needs acceptance before the next one starts.

## Try the editor experiment

The [GUI-01 report](../docs/gui/implementation/01-editor.md) explains the widget choice, measurements and limits. This standalone experiment edits an in-memory sample. Closing it discards all edits. It has no project open or save action.

From the repository root with CMake, Ninja, a C++20 compiler and Qt 6.4 or newer with Widgets and Test installed, run the following commands.

```sh
cmake -S gui/prototype -B target/editor-probe -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build target/editor-probe -j 2
./target/editor-probe/editor-probe
```

Select a range spanning green and highlighted text, choose **Strong** twice and inspect **Raw**. Return to formatted mode and type a literal bracket. Try **Undo**, select a marker and press Delete. Resize the window and toggle **Justify** on a long paragraph. The report includes automated test instructions.

## Contracts
- [Architecture and UI](../docs/gui/DESIGN.md)
- [Project filesystem and saves](../docs/gui/PROJECT_EDITING.md)
- [Semantic editor](../docs/gui/EDITOR.md)
- [Search, styles, assets and preview](../docs/gui/AUTHOR_TOOLS.md)
- [Compiler integration and build](../docs/gui/CLI_CLIENT.md)
- [CLI amendments](../docs/gui/CLI_AMENDMENTS.md)
- [Statistics and preferences](../docs/gui/STATISTICS_SETTINGS.md)
- [Tests and acceptance](../docs/gui/TESTING.md)
- [Roadmap](../docs/gui/ROADMAP.md)
