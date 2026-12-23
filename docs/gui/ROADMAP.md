# Incremental GUI plan

Start only task 00; each gate requires acceptance before next stage. Additive GUI package not root AGENTS replacement. CLI follow-ups may be individually implemented after GUI-00 author approval using tasks in this folder; verify real repo first. GUI-01 proof of concept blocking editor choice. Gate references are explicit dependencies, not agent delegation.

| Task | Deliverable | Prerequisite |
|---|---|---|
| [00](../../tasks/gui/00_COMPATIBILITY.md) | [Compatibility audit](implementation/00-audit.md) and approved CLI change plan | none |
| [CLI-01](../../tasks/gui/CLI_01_ENABLED.md) | Persistent flags | 00 approval |
| [CLI-02](../../tasks/gui/CLI_02_IMAGE_OVERRIDES.md) | [Profile image resolution](implementation/cli-02-image-overrides.md) | 00 approval |
| [CLI-03](../../tasks/gui/CLI_03_WHITESPACE.md) | [Whitespace-only diagnostic](implementation/cli-03-whitespace.md) | 00 approval |
| [CLI-04](../../tasks/gui/CLI_04_PROTOCOL.md) | [NDJSON and process audit](implementation/cli-04-protocol.md) | 00 and CLI-01–03 |
| [01](../../tasks/gui/01_EDITOR_FEASIBILITY.md) | [Editor feasibility experiment](implementation/01-editor.md) | 00; grammar approved |
| [02](../../tasks/gui/02_FOUNDATION.md) | [CMake foundation and CLI client](implementation/02-foundation.md) | 01, CLI-04 |
| [03](../../tasks/gui/03_WINDOWS_THEME.md) | [Native windows and preferences](implementation/03-windows.md) | 02 |
| [04](../../tasks/gui/04_PROJECT_TREE.md) | [Read-only tree and asset viewer](implementation/04-browser.md) | 03 |
| [05](../../tasks/gui/05_DOCUMENT_BUFFERS.md) | [Raw editor, saves, undo and project timer](implementation/05-editing.md) | 04 |
| [06](../../tasks/gui/06_STRUCTURE.md) | [Structural editing and build flags](implementation/06-structure.md) | 05 |
| [07](../../tasks/gui/07_SEMANTIC_EDITOR.md) | [Semantic editing and word counts](implementation/07-semantic.md) | 01, 06 |
| [08](../../tasks/gui/08_SEARCH.md) | [Find and replace](implementation/08-search.md) | 07 |
| [09](../../tasks/gui/09_STYLES_PREVIEW.md) | [Styles, images and print preview](implementation/09-author-tools.md) | 08 |
| [10](../../tasks/gui/10_BUILD.md) | [Build and diagnostics](implementation/10-build.md) | 09, CLI amendments |
| [11](../../tasks/gui/11_INTEGRATION.md) | [Integration and performance](implementation/11-integration.md) | 10 |
| [12](../../tasks/gui/12_RELEASE.md) | Linux release and acceptance | 11 |

All docs are specifications; no product code. Update docs against accepted actual CLI before coding; no schema bump without author decision. Keep private real manuscript outside public source unless independently authorized by owner; do not assume public example grants rights to other documents.
