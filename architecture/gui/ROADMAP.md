# GUI milestones

The completed tasks and implementation reports are archived below. The author approved [Rustaaja 0.1.0](12_RELEASE.md) on 2026-12-23. All GUI milestones are complete.

| Task | Deliverable | Prerequisite |
|---|---|---|
| [00](../archive/tasks/gui/00_COMPATIBILITY.md) | [Compatibility audit](../archive/gui/implementation/00-audit.md) and approved CLI change plan | none |
| [CLI-01](../archive/tasks/gui/CLI_01_ENABLED.md) | Persistent flags | 00 approval |
| [CLI-02](../archive/tasks/gui/CLI_02_IMAGE_OVERRIDES.md) | [Profile image resolution](../archive/gui/implementation/cli-02-image-overrides.md) | 00 approval |
| [CLI-03](../archive/tasks/gui/CLI_03_WHITESPACE.md) | [Whitespace-only diagnostic](../archive/gui/implementation/cli-03-whitespace.md) | 00 approval |
| [CLI-04](../archive/tasks/gui/CLI_04_PROTOCOL.md) | [NDJSON and process audit](../archive/gui/implementation/cli-04-protocol.md) | 00 and CLI-01–03 |
| [01](../archive/tasks/gui/01_EDITOR_FEASIBILITY.md) | [Editor feasibility experiment](../archive/gui/implementation/01-editor.md) | 00; grammar approved |
| [02](../archive/tasks/gui/02_FOUNDATION.md) | [CMake foundation and CLI client](../archive/gui/implementation/02-foundation.md) | 01, CLI-04 |
| [03](../archive/tasks/gui/03_WINDOWS_THEME.md) | [Native windows and preferences](../archive/gui/implementation/03-windows.md) | 02 |
| [04](../archive/tasks/gui/04_PROJECT_TREE.md) | [Read-only tree and asset viewer](../archive/gui/implementation/04-browser.md) | 03 |
| [05](../archive/tasks/gui/05_DOCUMENT_BUFFERS.md) | [Raw editor, saves, undo and project timer](../archive/gui/implementation/05-editing.md) | 04 |
| [06](../archive/tasks/gui/06_STRUCTURE.md) | [Structural editing and build flags](../archive/gui/implementation/06-structure.md) | 05 |
| [07](../archive/tasks/gui/07_SEMANTIC_EDITOR.md) | [Semantic editing and word counts](../archive/gui/implementation/07-semantic.md) | 01, 06 |
| [08](../archive/tasks/gui/08_SEARCH.md) | [Find and replace](../archive/gui/implementation/08-search.md) | 07 |
| [09](../archive/tasks/gui/09_STYLES_PREVIEW.md) | [Styles, images and print preview](../archive/gui/implementation/09-author-tools.md) | 08 |
| [10](../archive/tasks/gui/10_BUILD.md) | [Build and diagnostics](../archive/gui/implementation/10-build.md) | 09, CLI amendments |
| [11](../archive/tasks/gui/11_INTEGRATION.md) | [Integration and performance](../archive/gui/implementation/11-integration.md) | 10 |
| [12](12_RELEASE.md) | Linux release and acceptance | 11 |

The [architecture overview](../README.md) records current decisions. Archived reports describe the code and paths at the time of each milestone.
