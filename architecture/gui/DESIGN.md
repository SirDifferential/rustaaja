# GUI architecture and UI

## Scope and approved decisions

Rustaaja opens each book in its own process and native window. The desktop executable is `rustaaja` and the compiler is `rustaaja-cli`. The GUI edits project files directly. It runs compiler commands through QProcess using [NDJSON](../cli/NDJSON_PROTOCOL.md). The optional [saved-run reader](../PROOFREADING.md#saved-run-review) uses a separate JSON interface. Hunspell runs locally in the editor.

The [desktop build](../../gui/README.md#build-and-run) uses C++20, Qt 6 Widgets and toml++. Qt handles text layout and input. Plaintext files hold the manuscript. The application has no shared Rust library, persistent RPC service, database, import, cloud sync or Git integration.

Architecture modules: App/ProjectSession (single project lifecycle), ProjectStore (paths, TOML, mutation and document revisions), TreeModel (active/disabled/excluded/general files), DocumentStore (canonical UTF-8/undo buffers), EditorController (projection and lexical semantics), PreviewController, CliClient (streaming process), BuildController, DiagnosticsModel, StatsService, Settings/Theme. UI widgets do not directly manipulate metadata or execute CLI. Filesystem I/O or expensive work can be dispatched with generation IDs; avoid UI blocking, speculative worker pools and excessive mutexes. Qt GUI objects confined to GUI thread. Process-independent settings guarded by simple atomic updates/Qt settings synchronization; no shared project writer.

## Main window

The native title bar shows the project path and Rustaaja, with a trailing asterisk for unsaved edits. A resizable splitter places the project tree on the left and a single document or preview on the right. The editor toolbar provides styles, image insertion, approximate print preview, spelling navigation and **Show source**. The status bar shows manuscript words at left, document or selection words and today's net change in the center, and project open time at right.

- **File** handles projects, recent books, saving, builds, options and quitting the current window.
- **Project** provides style management, approximate print preview and project refresh. Builds with local proofreading also offer [saved run review](../../gui/README.md#review-saved-proofreading-runs).
- **Help** opens local crash diagnostics and About Rustaaja.

See the [desktop guide](../../gui/README.md) and [keyboard shortcuts](../../docs/hotkeys.md) for user workflows.

Use native widgets/dialogs, keyboard access, scalable icon resources, high DPI and mixed monitor testing. Do not impose forced X11. Wayland only window activation when compositor permits; show clear "already open" otherwise. Theme typed settings + Qt palette/QSS; do not copy proprietary Scrivener UI/theme. No theme input needed. See STATISTICS_SETTINGS.md.

## Project opening

Explicit project root selected/canonicalized. Check directory and book/structure files, but do not require tree validation success. Open invalid config in repair mode: show last known safe tree if any and physical registered-location browser, raw configuration files with syntax errors; disable unsafe structural mutations until relevant TOML parses. Cannot open unsupported schema for editing; allow read-only inspection. CLI absent or incompatible: raw/generic editing and safe local operations remain available when schema known; build disabled, actionable dependency info. No automatic conversion. One QLockFile or equivalent process ownership per canonical root independent from CLI build lock, no second editable instance. Use local activation IPC or OS request if feasible, no compositor bypass; stale lock recovery with process verification; no symlink-shared managed paths. On external changes use watchers plus revision checks, not synchronization button.

## Implementation history

The [compatibility audit](../archive/gui/implementation/00-audit.md) and [editor experiment](../archive/gui/implementation/01-editor.md) established the CLI boundary and the choice of QTextEdit. The [acceptance matrix](TESTING.md) covers the resulting implementation, including enabled flags, image overrides and whitespace warnings. The [release review](12_RELEASE.md) records the first approved release.
