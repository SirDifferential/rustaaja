# PR-07 — Review saved proofreading runs

**Implemented, awaiting desktop acceptance.** The GUI reviews saved CLI reports. Starting, resuming and configuring scans remain CLI operations. Opening a report must work offline without loading a model or starting an inference worker. No changes to manuscript text, project schema, exports or live spelling.

## Author workflow

1. In a proofreading-enabled build, **Project → Proofreading…** opens one non-modal window per project window. Reopening raises it. Allow moving it to a second monitor and editing the book while it stays open. Close it with the project.
2. Show the project's runs newest first, with local start time, mode, run status, duration, coverage and open finding count. Include **Refresh** and **Delete run…**. Opening a run keeps the run selector available. Show useful empty and unreadable-report states.
3. Keep the run summary above a split view. On the left, show the full manuscript tree in reading order with visual names and counts. On the right, show every open finding in file and text order. Initially show all files. Selecting a branch filters the list to its descendants. Provide **All files** and **Show resolved**.
4. Each finding shows the scene, line and column, check when available, evidence quote and uncertainty. Show longer evidence and the stored reason in a detail pane. A check description is not an explanation of what is wrong. Keep missing check names and unverified work distinct from actual findings.
5. A single click opens the source in the main editor, selects the reported span and scrolls it into view. The review window remains open. **Resolve** removes just that occurrence from the open list and updates counts and tree colours. It neither edits text nor dismisses matching words elsewhere. Allow **Reopen** from the resolved list.

## Coverage and colours

Report two different percentages so a completed chapter-only scan cannot be mistaken for a completed novel.

- **Manuscript scanned** measures fully screened, unchanged prose files against all current eligible `.txt` files under `manuscript/`, including disabled and unregistered files. Show the numerator and denominator. Mark files outside the selection in gray. Report known files without checkable text separately. Show a dash for an empty denominator. Show any selected dedication and back matter separately from the manuscript total.
- **Run screening** measures required checks completed against checks planned for the selected files. Reuse CLI accounting for each mode and exclude optional rereads. Show pending verification, failed work and the CLI status separately. If a checkpoint lacks a reliable denominator, report known counts only. Resolve never increases coverage.

Use text labels and counts alongside colour, with legible foregrounds in all themes.

| Scene state | Display |
| --- | --- |
| Open findings, including uncertain findings | Yellow with the open count and any incomplete or changed warning |
| Screening and verification complete, no open findings | Green, labelled clean or all resolved |
| Unscanned, excluded or no checkable text | Gray, with the specific reason |
| Partially scanned, awaiting verification, failed, changed or missing | Gray with a warning and reason when there are no open findings |

Show folder counts for open findings and incomplete files. Retain reports for missing or moved files under a separate section. Optional rereads alone do not block green. Distinguish the CLI's unverified requests from the author's unresolved findings.

## Implementation stages

### PR-07a — Run discovery and summary

- [x] Gate the menu and review code with the existing `RUSTAAJA_LOCAL_PROOFREADING` option. Preserve the configured default. Handle a mismatched CLI with a clear message. Keep live spelling working in both builds.
- [x] Keep report access and lock handling in the Rust CLI. Provide a small versioned JSON interface for listing runs, reading review details, saving resolution changes and deleting a run. Reuse the status reader and the existing run directory lock. Keep compiler NDJSON and resumable checkpoint semantics unchanged.
- [x] Add independent project identity and explicit UTC start and last checkpoint times for new reports. The current combined resume fingerprint includes settings and model metadata, so it cannot identify a book by itself. Use a project-root identifier stored outside the book. Allow explicit association for moved projects and older runs. Suggest legacy matches using project-relative paths and exact revisions. Never rely on filenames alone or silently mix projects. Hide unrelated evidence by default.
- [x] Read existing version 1 single-sweep and overnight reports. For old reports derive start time from the nanosecond run ID when valid. Display `elapsed_seconds` as accumulated execution time. Do not infer completion time by adding duration across pauses. Detect interrupted runs using the lock. Read active runs as snapshots and allow refresh.
- [x] List saved model runs only initially. Deterministic proofreading currently writes no run directory. Saving those runs would be a separate decision.

### PR-07b — Window, tree and findings

- [x] Implement the non-modal window and summary. Load summaries and selected-run details asynchronously, and discard stale replies when switching projects or runs. Render report fields as plain text. Show selected checks, scope, errors and pending verification without requiring the author to inspect JSON.
- [x] Build the tree from the current project inventory, then overlay the selected report. Support partial, interrupted and failed runs. Include findings even when an old report lacks a check label or confidence. Verify that partial and changed files cannot look clean after resolving their last finding.

### PR-07c — Editor navigation

- [x] Reuse the project browser and build diagnostic selection logic. Validate project-relative paths, UTF-8 byte boundaries and end-exclusive ranges. Map through formatted text for inline markup, Unicode and CRLF. Temporarily reveal raw source when necessary without changing the author's editing preference.
- [x] Compare the report revision with the actual editor buffer, including unsaved edits. If it changed, reselect only an unambiguous exact evidence match in the same file and label it relocated. If missing or ambiguous, mark the finding stale and offer the original line as a reference without selecting a guessed word. Never overwrite an edit or silently discard a finding.

### PR-07d — Resolution and deletion

- [x] Save resolution state atomically in a private per-run sidecar. Keep `report.json` intact. Identify an occurrence by run, path, source revision, check, range and evidence, with a tie-breaker for identical records. Preserve decisions across restarts and resume when the occurrence is unchanged. Keep later runs independent.
- [x] Confirm **Delete run…** with run time, ID and scope. Delete the entire selected run directory, including review state and any extra files. Warn explicitly about extra files. Check the directory lock again at deletion and refuse active runs. Limit deletion to validated run directories inside the private report root. Never follow links. Show failures and refresh the list.

### PR-07e — Acceptance

- [x] Test feature on and off, missing runtime, project isolation, older reports, corrupt reports, interrupted and active runs, deletion safeguards and persisted resolution. Use small synthetic fixtures. Do not commit real reports.
- [x] Test navigation while editing, repeated quotes, moved files, changed text, styled spans, multibyte text and CRLF. Verify that the window stays open and that review actions preserve text, undo history and build output.
- [x] Test chapter-only selection, partial screening, completed screening with pending verification, optional rereads and all-resolved scenes. Exercise a large findings list and both light and dark themes.
- [ ] Check second-monitor behavior in a desktop session.
- [x] Run CLI and Qt tests and packaging checks in both configurations. Update the desktop guide, CLI report reference, feature documentation and architecture for the saved-run workflow.

## Implementation and verification

The [desktop guide](../../../gui/README.md#review-saved-proofreading-runs), [CLI reference](../../../docs/proofreading.md#review-saved-runs) and [design](../../PROOFREADING.md#saved-run-review) describe the workflow and version 1 review interface. There are no new dependencies. Existing reports remain unchanged when linked or reviewed. The reader requires private regular report and sidecar files up to 64 MiB each. An unreadable run is listed under **All projects** with an error and cannot be deleted from the reader.

- Tested on Linux with Rust 1.85.0, GCC 13.3, CMake 3.28.3 and Qt 6.4.2. Ran `CARGO_NET_OFFLINE=true ./test.sh -DRUSTAAJA_LOCAL_PROOFREADING=ON` and `OFF` with separate build directories. Enabled passed 135 Rust tests and 14 Qt and package suites. Disabled passed 106 Rust tests and 13 suites. The two ignored Rust entry points in the enabled build are controlled workers invoked by their parent tests.
- `cargo fmt --all -- --check`, `cargo clippy --locked --offline --all-targets -- -D warnings` with and without `--features local-proofreading`, clang-format 18 checks on changed Qt files, and `git diff --check` passed.
- The Qt review suite passed offscreen, with `QT_QPA_PLATFORM=xcb xvfb-run -a` and with `with-headless-wayland`. Fixtures exercise a 1,500-finding list, project association, incomplete and missing files, optional rereads, editor navigation and undo, resolution, deletion and incompatible CLI handling. The Rust suite exercises active locks, changed snapshots, corrupt and unrelated reports, duplicate occurrences and safe deletion.
- Inspected older local report summaries read-only. No live inference was needed for report review. No existing report was linked, resolved or deleted during testing. The headless displays cannot verify dragging the window between physical monitors.

## Opening reports from another environment

The [Open workflow](../../../gui/README.md#review-saved-proofreading-runs) supports different state directories and absolute project paths. The review test starts with an empty local list and selects a report in a hidden folder. CLI tests cover a foreign project link, a local run sharing its ID, deletion and reassociation refusal, resolution persistence, standalone copies and rejection of reports inside the book.

Rust 1.85.0 and Qt 6.4.2 on Linux passed offline `./test.sh -DRUSTAAJA_LOCAL_PROOFREADING=ON` (136 Rust tests and 14 CTest suites), locked Clippy with warnings denied, Cargo formatting, clang-format and `git diff --check`. The final review test passed offscreen, on Xvfb and on headless Weston with both desktop and kiosk shells. During test development, showing the picker after the large fixture triggered a headless Weston kiosk crash and a Qt Wayland input-device fault under the desktop shell. The final test enters the path immediately and exercises the empty state first. Physical KDE file picker behavior remains unverified. No model or manuscript edits were needed.
