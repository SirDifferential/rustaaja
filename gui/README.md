# rustaaja GUI

The planned Linux desktop application uses C++20, Qt 6 Widgets and CMake. It edits project files directly and invokes the compiler via NDJSON. The desktop executable will be `rustaaja` and the compiler is `rustaaja-cli`. See the [compatibility audit](../docs/gui/implementation/00-audit.md) and [enabled flags report](../docs/gui/implementation/cli-01-enabled.md).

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
