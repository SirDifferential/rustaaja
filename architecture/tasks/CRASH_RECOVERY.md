# Local crash diagnostics

Implemented for both standard and model-enabled Linux packages. Awaiting acceptance. See the [operator guide](../../docs/crash-diagnostics.md). CR-01 and the edit recovery part of CR-02 were dropped. Keep normal autosave unchanged (120 seconds by default). No recovery snapshots, restoration UI or application-managed memory dumps.

## Capture decision

Use Rust panic locations and Linux fatal signal handling. Omit Breakpad and Crashpad. The goal is one trustworthy source file and line when available. Full stack traces are outside scope.

For a Rust panic, retain only a known source identifier and position as location data. For a native fault, use the interrupted instruction pointer to obtain a module-relative code offset for a known build. Never save stack or heap contents, register dumps, faulting data addresses, raw signal contexts, core files or minidumps. Do not collect OS-generated dumps.

An abort may point into the runtime, and optimized code can lack a precise line mapping. Show the available module and offset or “source location unavailable” when the application line cannot be established. Never present a guessed line or the crash handler itself as the cause.

## CR-03 — Capture and release packaging

- [x] Keep optimized builds. Generate debug information for the Rust CLI and every first-party C++ target linked into the GUI. Include both matching debug symbol files in the release archive alongside the executables. Record executable build IDs and the source revision. Verify the match before resolving addresses, including when opening a report after an upgrade.
- [x] Bundle the corresponding first-party Rust and C++ source files from the build inputs, preserving repository-relative paths. Restrict the viewer to a package manifest of known source files. Exclude projects, examples, build directories, dependencies and machine-specific paths. Show a short read-only excerpt with the reported line highlighted. Source and symbol lookup must work offline.
- [x] Write a private file per crash under `$XDG_STATE_HOME/rustaaja/crashes/` (normally `~/.local/state/rustaaja/crashes/`). Capture minimal data at failure time. Use only signal-safe operations in a fatal signal handler. Resolve addresses and format the human-readable report outside the handler. Keep CLI stdout and NDJSON clean. Preserve the original failure status and avoid duplicate reports for a CLI child crash or a panic followed by abort.
- [x] Include component, version, revision, build ID, timestamp, OS, applicable Qt version, signal or panic category and best available source location. Use module-relative offsets if exact symbols are unavailable. A hard kill or power loss may leave no report. Expected errors, cancellations and normal exits are outside scope.
- [x] Exclude manuscript contents, arguments, project and user paths, raw panic messages, environment variables and memory dumps. Document retention, manual cleanup and the distinction from OS-managed core dumps.

## CR-02 — Review pending reports only

- [x] On GUI startup, open one diagnostics window if pending GUI or CLI reports exist. Group multiple reports and avoid duplicate prompts across windows. Allow reopening processed reports from Help. **Mark reviewed** clears the pending flag, **Later** or closing leaves it pending, and **Delete** removes the local report.
- [x] Show the exact plain-text report available through **Copy report**. Append the displayed source excerpt when available. Never open arbitrary paths or links supplied by a report.
- [x] **Open GitHub issue** opens [the repository issue form](https://github.com/SirDifferential/rustaaja/issues/new) in the browser only on explicit request. Provide a repository crash template with sections for reproduction steps, expected behavior and pasted diagnostics. Pass only a fixed template name in the link. Copying, pasting and submitting are separate user actions. No telemetry, uploads or automatic clipboard access.

## CR-04 — Focused acceptance checks

- [x] Trigger a synthetic C++ fatal signal and a Rust panic using the explicit test controls in isolated sessions. Verify the packaged symbols and offline source excerpts identify the correct locations. Check that missing or mismatched symbols degrade gracefully.
- [x] Reopen the GUI with both reports, defer one, acknowledge the other and verify the next launch. Check that normal exits and cancellations produce no reports.
- [x] Seed private strings and paths. Check the raw record, report, clipboard text and issue URL for leaks. Verify Rustaaja creates no dump files. Intercept browser opening in tests so nothing is submitted.

## Implementation and verification

- The CLI accepts `--test-crash` as its sole argument before project discovery. The Rust panic hook retains the source position in thread-local memory. Only a panic escaping the command writes a record. The original unwind continues. Linux fatal signals in both programs use the same small [C handler](../../cli/src/crash.c). It records a fixed set of fields and a hexadecimal offset only for instructions inside the main executable's code segment. It requests core suppression and re-raises the signal with the default disposition.
- A successful CLI invocation leaves the diagnostics directory untouched. The GUI prepares it for review. Files use exclusive creation with mode 0600 under an owner-only directory. A Qt lock limits review to one process at a time. The startup view selects pending files. Reviewing changes the suffix and deleting removes the record.
- Release builds use optimized line tables. GNU objcopy extracts both symbol files from the original build products on every packaging run. The viewer checks ELF build IDs with readelf and asks addr2line for the location offline. The [source allowlist](../../cmake/DiagnosticSources.cmake) embeds first-party source in Qt resources. Update it when adding files. The clipboard includes the summary followed by the displayed source excerpt in a fenced Markdown code block, separated by a blank line. When source is unavailable, only the summary is copied. The GitHub link has a fixed template name and no report data.
- Linux x86-64, Rust 1.85.0, GCC 13.3.0, Qt 6.4.2 and GNU binutils 2.42. Ran `cargo fmt --all -- --check`, `git diff --check` and `cargo clippy --locked --offline --workspace --all-targets -- -D warnings` with and without `--features local-proofreading`. All passed.
- Xvfb with the packaged binaries exercised both crash controls, inspected the actual source lines, reviewed one report, deferred the other and reopened the pending one. Removing the GUI symbols or substituting the CLI symbols left the offset and no guessed line. The Qt test intercepted browser navigation and checked clipboard contents and privacy. No issue was submitted. AArch64 and a real desktop session were not exercised.
- Ran `./test.sh -DRUSTAAJA_LOCAL_PROOFREADING=OFF` and `ON` offline in separate build trees. An initial concurrent run exposed eager creation of an empty CLI state folder and one EPUBCheck invocation without a valid JSON report. After deferring CLI directory creation to crash time, both sequential suites passed including the EPUB exports. Rust passed 106 and 129 tests respectively, with two model worker entry points invoked via parent tests. All 13 Qt and package checks passed in each configuration.
