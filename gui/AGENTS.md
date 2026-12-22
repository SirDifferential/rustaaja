# GUI implementation instructions

These supplement, not replace, the existing repository's root AGENTS.md. Work only on assigned task. Read gui/README.md and linked contracts. Escalate contradictions; author decisions supersede prior proposals. GUI-00 compatibility audit and approved CLI amendments, then GUI-01 editor feasibility are blocking gates. Do not change stable project/protocol versions or introduce migrations without author approval; if CLI is still pre-release follow its existing schema-1 policy.

- Native C++20 Qt 6 Widgets, CMake, Qt Test; Linux Wayland first, X11 optional, isolate platform integration. No Electron, web UI, frameless window, custom text engine, direct Rust ABI or duplicate exporter.
- Plain UTF-8 and TOML remain sole manuscript authority. UI text/HTML/QTextDocument formats are derived and never serialized as source. Strict UTF-8 decode; no silent normalization/replacement. Raw editing may temporarily be invalid; semantic editing must preserve valid markup or refuse safely. Compiler remains authoritative.
- CLI calls use explicit argv, QProcess, NDJSON on stdout, stderr separate; no shell or Git operations. Keep UI responsive; no full CLI invocation per keystroke. Never claim successful compilation from an artifact event alone.
- Safe atomic saves, revision checks, collision preflights, rollback ordinary multi-file failures; no database, extensive synchronization, persistent crash-recovery or automatic merge. Source edits must not be lost silently. No structural undo, including rename; text undo only.
- Follow actual schema and preserve unknown configuration rather than reserialize destructively. No automatic image transformations, no conditional prose variants until approved. Keep theme and stats separate from export formatting.
- No proprietary font bundling; use installed Sitka Text or explicit fallback. No bright white application panels. Native decorations/dialogs and high DPI.
- No private manuscript fixtures or logs, no generated giant novel. Use small representative fixtures, author-approved external sample for integration. Respect existing repository licensing and external dependency constraints.
- Record evidence of tests, proof-of-concept decisions, known limitations and acceptance. No speculative GUI functionality or spellchecking now. Stop when assigned task complete; ask for review before next milestone.
