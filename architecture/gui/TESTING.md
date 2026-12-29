# Verification and acceptance matrix

For each task record compiler commit, Qt version, OS/session (Wayland/X11), exact build/test commands, result, skipped checks and rationale, author approval for changes. CMake configure/build/CTest and Qt Test, real CLI integration plus fake subprocess fixtures; run existing Rust tests on any CLI amendment. Do not retain unpublished author content in code/tests/logs. External actual novel with consent, small synthetic fixtures only (no massive generated novel).

| ID | Acceptance |
|---|---|
| G01 | Independent native windows/processes, title path+name and dirty *, duplicate canonical project activates existing where allowed, no second writer; recent list/clear, file menus, native OS decorations, About version/OS/hash/license, no Git. |
| G02 | Linux native Wayland, optional X11, high DPI and mixed scaling, native keyboard/mouse behaviour, dark editor black/green, Sitka if installed/fallback, UI font/theme never affect outputs. |
| G03 | Read-only and editable tree based on manifest order, **Other files** and **Assets** browser, images/unsupported file sizes, ctrl/shift selection, collapsed nodes, path remap, invalid metadata repair mode even failed CLI tree. |
| G04 | Same-parent reorder metadata only, cross-parent physical moves, creation, rename/properties, enabled toggles preserve descendant flags, empty containers editable, registration from **Other files**, multi-drag legal only, delete local confirm, no structural undo. |
| G05 | Preflight duplicate/collision/path confinement/symlinks, stage and rollback ordinary failure (inject failing manifest write after move), don't overwrite unrelated data; crash/rollback limitations reported. |
| G06 | Strict UTF-8 no lossy save, raw source unchanged no-op, semantic tags completely hidden in formatted editing, nested colours, raw highlight, no HTML/RTF persistence. |
| G07 | Boundaries: inside inherits, outside ordinary; mixed selection apply all, fully styled toggle off, split removal, nested styles, block expansion, whitespace-only avoid, empty tag cleanup, paragraph boundary/source escaping, image directives atomic. |
| G08 | Qt visual/true-line navigation (resize, Home/End, Up/Down, preferred x, Ctrl+word/true-lines, shift selection, Ctrl+delete, Enter once), Unicode non-BMP, combining, CRLF, IME, clipboard internal fragment vs external literal, invalid tag clipboard fallback. |
| G09 | Text-only per-buffer undo stacks, grouping/redo, switch retains history, configurable 10k/budget, no structural undo, dirty state exact when undoing to saved content. |
| G10 | Autosave dirty only 120 sec default, Ctrl+S all, normal close saves, atomic write failures retain old file/buffer, external change clean reload and dirty prompt, deleted dirty recreate/discard, close failure abort/explicit discard, no manual refresh needed. |
| G11 | Search/replace visible prose not hidden tags/attrs, literal bracket replacement escapes in formatted mode, current raw literal, case/whole word, project scope optional **Other files**, preview mass replacement, per-doc undo, stale paths/revision reported. |
| G12 | Style wizard simple registry/color and empty profile definitions, rename token-aware across disabled scenes (escaped literal not changed), used tag deletion blocked and clickable refs, type changes blocked, rollback, no export style UI required. |
| G13 | Separate approximate preview current scene PDF profile, resolves image override, no actual build or print guarantee, insert image directive with validated attributes, no resize. |
| G14 | NDJSON split byte/chunk/CRLF, malformed/truncated JSON, unknown event, version mismatch, seq mismatch, exit nonzero/crash/terminal mismatch, noisy stderr, missing CLI, cancellation and generation stale, no false success. |
| G15 | Build selection tri-state active only and no persistent mutation, full omits selectors, partial union exact paths/labels, profile discovery, save before build/freeze, diagnostics severity and stale, source offset conversion, valid artifact atomic copy; failed build/copy preserves destination. |
| G16 | Local word count excludes tags/attrs, selection count, parent+child dedup, inactive exclusion/unknown counts, dirty revisions, selected build counts, compare Unicode cases with actual CLI. |
| G17 | Signed session net words +/− including undo/redo/discard, save no double count, structure/disable changes no delta, external reload no authored delta, session reset, **Other files** excluded. |
| G18 | Project timer idle/minimized counted, monotonic checkpoint and close, reopen accumulation, duplicate process prevented, save failure retry no double-add, corrupt stats not overwritten, crash loss limited to since checkpoint; no manuscript/export effect. |
| G19 | [Enabled flags](../archive/gui/implementation/cli-01-enabled.md), [image overrides](../archive/gui/implementation/cli-02-image-overrides.md) and [whitespace warnings](../archive/gui/implementation/cli-03-whitespace.md) preserve CLI defaults. Skip inactive content, export only the resolved image variant and check warnings in strict mode. |
| G20 | Reasoned 500k manuscript and 1.5m aggregate buffer estimate, active layout only, memory/time measurements on representative scenes/external approved sample, responsive build/save/search, no massive synthetic fixture. |

## Essential failure cases

- Invalid UTF-8, unknown/unclosed/crossed tags, literal escaped tags, non-BMP/combining and NBSP, nested block/inline, blank lines vs true lines, malformed image attrs. No-op formatted/raw switch exact bytes.
- Formatted replace hello world -> [emphasis]hello world inserts escaped bracket literal and no new registered tag. Plain paste similarly; internal recognized semantic paste retains style.
- For raw source containing invalid markup, raw save permitted but compiler reports error and formatted view refuses safe projection; never silently remove content.
- Watch own atomic rename saves, outside edit during autosave, external branch switch/structure change, dirty file removed, disk full/permissions, close anyway explicit. No false clean status.
- Parent and child selected simultaneously, multi-selection different parent drag rejected, disable part then re-enable retains disabled child; full vs partial all-selected behavior doesn't drop front/back by accident.
- Fake CLI emits fragmented UTF-8, error after artifact, exit 0 without terminal, cancel, source change, bad path artifact outside build. Destination old file untouched on failure.
- Session stats clock injectable for deterministic checkpoint tests without waiting two minutes; project time local state never compiler data; dimension estimates not guaranteed.

User acceptance: manual keyboard and theme inspection on user's Wayland environment and sample novel, real CLI export and critique selection, no repo manuscript additions. See the separate [live spelling tests](../tasks/proofreading/04_SPELLING_ACCEPTANCE.md). Document unresolved feasibility and limitations rather than claim validated features. Release review with G01–G20 evidence.
