# Working on novel

Read the [user documentation](docs/using-rustaaja.md) and [architecture](architecture/README.md) relevant to the change. Keep scope to the assigned work. A separate GUI can use the CLI and NDJSON as its integration boundary.

- The author's explicit decisions override examples/references. Never reverse-engineer or reproduce Scrivener's WYSIWYG/RTF, generated CSS, page-style proliferation, or implement an importer. One-time private extraction outside this repo is permitted only with author agreement.
- Rust CLI and library core; Linux first. No Python application. Prefer justified maintained libraries (TOML, ZIP, XML, Unicode) and existing typesetter/validators; avoid homegrown alternatives. Isolate OS and engine integration. Record versions and rationale in decision records.
- Keep framework, GUI, Git, database, sync, import and editor behavior outside the compiler. Avoid speculative features.
- Project text, metadata and assets are canonical. Compilation, validation, tree and stats never modify them. Strict UTF-8; no source normalization or silent content omission; diagnostics for invalid tags and missing resources. Never execute manuscript/config code.
- Schema version stays 1 during development. Update contracts, examples and fixtures together after approved changes. No migrations, compatibility shims or version bumps before release. After release require approved versioning/migration policy.
- Keep private manuscripts, reference projects, exports and identifying logs out of the repository. The author authorized the public example in `examples/wanderers-journal-2/`, including its licensed artwork. Small original fixtures; no generated or stored 500k-word test corpus. 500k words/50k per chapter/100 scenes per chapter are architecture targets, not hard limits.
- Do not silently relax validation to make fixtures pass. Compile to staged output, validate, then publish; failures preserve prior good artifacts. No uncontrolled deletion or shell interpolation. Use project-bound paths and deterministic outputs where feasible.
- Run formatting, lint, unit/integration and relevant artifact validators at each milestone. Record commands, versions, pass/fail, skipped checks and reasons. A compiling program alone does not satisfy acceptance.
- When a spec is ambiguous, present the conflict and a recommended resolution; obtain approval before modifying a public contract or expanding scope. Record technical decisions in `architecture/`. Wait for acceptance before starting another milestone.
