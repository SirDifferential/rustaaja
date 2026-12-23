# NDJSON integration and build workflow

## Baseline and compatibility

The desktop executable is `rustaaja`. Find `rustaaja-cli` by configured absolute path, as a sibling or on PATH. Check the executable and version. Help and version output are human-readable. Use the [CLI reference](../cli/CLI_SPECIFICATION.md) and [NDJSON protocol](../cli/NDJSON_PROTOCOL.md) for all operations. Keep integration at the process boundary.

Use `--project PATH --format ndjson` before the command for existing projects and `--format ndjson init DIRECTORY` for creation. Probe compatibility with a read-only `tree` invocation. Confirm a valid v1 stream with boolean `enabled` and `effective_enabled` fields before writing enabled flags. Report missing or incompatible tools. A broken tree leaves compatibility unconfirmed. Keep local browsing and repair available. Discover profile names and targets from the project’s TOML files. The CLI validates the selected profile.

## Process client

- Run QProcess asynchronously with an explicit program and argument list, using the canonical project directory as the working directory. Avoid a shell. Allow one validation or mutating job at a time per project. Other windows remain independent. Avoid per-keystroke calls.
- Retain the canonical root and job generation. Ignore late callbacks. Keep stderr separate from the NDJSON stream. Show arguments, phase names and local logs without exposing manuscript content or sending telemetry. Phase labels give no percentage.
- Buffer stdout bytes to LF, accepting CRLF. Decode complete lines only, since a read can split a UTF-8 scalar. Bound line and log storage. Report overflow and reject malformed JSON, missing required fields, unsupported versions and an unterminated final line.
- Check command, version, sequence starting at 1, start and terminal events, phase pairs, diagnostic counts and exit agreement. Ignore compatible extra fields and unknown event types while checking their envelopes. Drain queued output before deciding the outcome. Require a complete successful stream and normal zero exit. A crash, cancellation or malformed stream prevents success.

## Cancellation

On Linux establish a private session or process group before launching tools. Verify it belongs to the job and is separate from the GUI. Mark the job cancelled first. Send SIGTERM to the group, wait for a bounded grace period, then SIGKILL remaining members even if the CLI has exited. Drain pipes and confirm shutdown before allowing writes. Never signal the GUI group or a reused process ID.

Report failures to establish containment or account for surviving processes. Detached descendants can escape the group. Leave staging directories, locks, the ownership manifest and published artifacts alone. See the [cancellation probes](../archive/gui/implementation/cli-04-protocol.md#cancellation).

## Diagnostics

Capture saved input revisions, profile scope and strict flag at launch. Invalidate affected results on local or external changes to scenes, assets, profiles, metadata or structure, including changes while draining queued output. The CLI has no per-scene completion event. See the [validation decision](../archive/gui/implementation/cli-04-protocol.md#validation-and-freshness).

| State | Condition |
| --- | --- |
| Red | Current file error |
| Yellow | Current file warning without an error |
| Green | Active scene without warnings or errors after successful whole validation for the exact saved state and options |
| Neutral | Stale, unchecked or silent during a failed or incomplete validation |
| Dim | Disabled entry |

Aggregate active descendants in descending priority of error, warning, unknown and success. Keep project-level failures visible. Fileless diagnostics belong at project level. Keep local repair available when validation or statistics fail.

Use emitted severity, code, source path and half-open byte span. For the matching revision, convert UTF-8 offsets to UTF-16 and then to the visible editor position. Double-click opens the file and positions the cursor. For hidden spans use raw mode or the nearest visible text. List messages in the tooltip.

## Build dialog (File → Build)

Display active narrative scenes in manifest order. Derive tri-state parent checkboxes from active leaves. Toggling a parent affects its leaves, selecting a child leaves siblings unchanged. Keep selection temporary and separate from persistent enabled settings. Omit disabled and unregistered entries or explain why they are read-only. Show the [selected word total](STATISTICS_SETTINGS.md) and reject an empty selection.

- Default to full when all active leaves are selected. Send no selector. Include profile-controlled front matter, cover, part headings, contents and back matter.
- Partial builds keep original chapter numbers and selected named sections. They omit visible part headings, front matter, contents and back matter. EPUB retains mandatory navigation. There is no independent front or back selection or conditional scene variant. An explicit partial request covering all narrative scenes still needs a selector.
- Pass each canonical path as a separate value after its own `--scene`. Deduplicate and use one coarser selector kind only when exactly equivalent. Numeric ranges include intervening named chapters. If the OS rejects the argument list, report the launch failure and suggest fewer selections. Never silently switch to a full build, split into multiple artifacts or rewrite the manifest.

Offer EPUB, ODT and PDF, matching profiles, Validate, Build, Cancel, a log and a strict toggle defaulting to off. Before running a build, use native Save As with the expected extension and overwrite confirmation. Refuse destinations in project sources, configuration, assets and CLI-owned output paths. Opening an existing artifact is a separate action.

Save dirty buffers before validation or building. Abort on unresolved conflicts or save failure. Freeze mutations until the job stops. Check the whole active project, including unselected content, with the selected profile unless checking all profiles was requested. Show clickable errors and warnings.

## Delivering a build

Require the current saved generation, successful terminal event and normal zero exit. For a single target require exactly one artifact matching the requested target, profile and partial flag. Resolve the reported path under the canonical project root and verify a regular, unaliased file directly inside `build/` with the expected extension. Reject absolute paths, traversal, links and changes during the copy. Never predict the partial filename.

Copy to a temporary file beside the confirmed destination. Check the write and commit atomically. Preserve the existing destination on failure or cancellation. Leave generated files and the ownership manifest in place. If copying fails, report the built path and offer to retry the copy after rechecking it. Open editable ODT copies in an external editor. The GUI needs no separate exporter or arbitrary-path CLI flag. If Build All or Clean is exposed, use the existing CLI operations and respect their ownership and locking rules.
