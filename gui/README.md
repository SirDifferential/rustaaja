# rustaaja GUI

The planned Linux desktop application uses C++20, Qt 6 Widgets and CMake. It edits project files directly and invokes the compiler via NDJSON. The desktop executable will be `rustaaja` and the compiler is `rustaaja-cli`. See the [compatibility audit](../docs/gui/implementation/00-audit.md) and [enabled flags report](../docs/gui/implementation/cli-01-enabled.md).

Read the [repository instructions](../AGENTS.md), [GUI instructions](AGENTS.md) and [roadmap](../docs/gui/ROADMAP.md). Each milestone needs acceptance before the next one starts.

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
