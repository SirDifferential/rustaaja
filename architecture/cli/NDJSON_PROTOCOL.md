# NDJSON protocol v1

Use `--format ndjson` with any [CLI command](CLI_SPECIFICATION.md). Read stdout as UTF-8, one newline-terminated JSON object at a time. Each record is flushed immediately. Embedded newlines are escaped. Keep stderr separate. Help and version output remain human-readable.

Every event carries `v` (1), `event` (string), `seq` (an integer starting at 1 and incrementing by one) and `command` (the subcommand name or null). Protocol and project schema versions are independent. Ignore unfamiliar fields and events.

The first event is `operation_started`. Expect one `operation_finished` event even on handled errors. Treat a missing terminal record, a false success flag or a nonzero process exit as failure. The reported exit code should match the process status. Cancellation or a crash can truncate the stream.

The `command` key is always present. Use `"command": null` on every record only when the command is missing or unknown. Emit `E0401` and exit 2. A recognized command retains its name even when its arguments are invalid. `E0902` and exit 4 are reserved for recognized commands awaiting implementation in development builds. Argument failures include the normal start and terminal records.

| event | Required additional keys |
|---|---|
| operation_started | project: string; target: string or null (all allowed) |
| phase_started / phase_finished | phase: string; finished also success: bool |
| diagnostic | severity: info/warning/error; code, message: strings; file: string or null; span: object or null; optional related array of {file,span,message} |
| excluded | path: string, kind: scene/chapter/part/file |
| tree_node | path: string, parent: string or null, kind: part/chapter/scene/backmatter, label: string, number: integer or null, enabled: boolean, effective_enabled: boolean |
| stats_row | path: string or null, kind: manuscript/dedication/backmatter/total/chapter/scene, words: nonnegative integer |
| artifact | target: epub/odt/pdf, export_profile: string, path: string, partial: bool (only after successful publication) |
| removed | path: string |
| initialized | project: string |
| operation_finished | success: bool, exit_code: integer, errors, warnings, infos: integer |

A span contains zero-based `start_byte` and exclusive `end_byte` offsets into the original UTF-8, plus one-based `start_line`, `start_column`, `end_line` and `end_column`. Columns count Unicode scalars. Diagnostics with no source location use a null span.

Phases include `load`, `parse`, `validate`, `resolve`, `export_epub`, `export_odt`, `export_pdf`, `verify`, `publish` and `clean`. Only applicable phases appear. Pair start and finish events by phase name. Phase counts do not estimate percentage complete.

The tree retains every registered node in manifest order. `enabled` reports its own setting (default true). `effective_enabled` also requires every ancestor to be enabled. Only active numbered chapters receive a number. Structure counts include disabled entries. To count active entries, filter the tree by `effective_enabled`. Older v1 binaries lack both fields and reject the new TOML key. Check for both fields before writing it.

When reporting inventory, the CLI emits one `I0102` informational diagnostic for each explicit false setting, including one beneath a disabled ancestor. Inherited disabling alone produces no diagnostic. Each diagnostic increments `infos` once. Only unregistered paths generate `excluded` events.

Strict mode preserves warning severity and counts even when the outcome is failure. Each exclusion emits both an `I0101` diagnostic and an `excluded` event. Only the diagnostic increments `infos`. An `artifact` event identifies a published file. A later publication failure can still make the overall operation fail.

## Validation and source revisions

Each operation starts a new sequence. The `project` field reflects the supplied start path or init destination and may be relative. On argument errors it can default to `.`. Keep the actual working directory, canonical project root and job identity separately. Use the [CLI exit codes](CLI_SPECIFICATION.md) together with the terminal record.

A successful `validate` covers the active manuscript, dedication when present and the requested profile scope. There is no per-scene completion event, source digest or editor revision in the stream. Record the saved input revisions, profile scope and strict setting when launching. Invalidate results after intervening changes. Only a current whole validation can establish success for active scenes without warnings. A failed or truncated check gives no assurance for silent scenes. Tree, statistics, phase and artifact events alone cannot establish validation success.

## Process and publication

- Buffer stdout bytes through LF before decoding UTF-8. Clients can accept CRLF. Check required fields, the matching command, consecutive sequence numbers, phase pairs, diagnostic counts, first and last events, normal exit and exit-code agreement. Reject malformed or unterminated records. Keep stderr separate. Failure diagnostics can occur before or after a phase finishes.
- An oversized argument or environment can prevent launch with `E2BIG`. No event stream exists then. Preserve the requested selection. A selector covering all narrative scenes still produces a partial export.
- External validators and engines can outlive a terminated CLI. On Linux, clients that need cancellation should manage a private process group for each operation. See [cancellation and recovery](../archive/gui/implementation/cli-04-protocol.md#cancellation).
- A build or clean takes a nonblocking exclusive lock on the build directory during output work. Validation does not lock the manuscript. Build checks watched inputs again before publication. This cannot guarantee that an editor still displays the checked revision.
- Read artifact paths relative to the project root. Confirm target, profile, partial flag and file confinement before copying. Use the reported path, including any selection fingerprint. Each file publishes separately. On a late failure, earlier committed files can have artifact events even though the operation failed. Preserve the external destination on failure or cancellation.

## Synthetic replay streams

These complete UTF-8 captures come from [the replay test](../../cli/tests/integration.rs). The commands use `rustaaja-cli --project . --format ndjson` in a disposable starter. The disabled chapter has an enabled child. An unregistered file is excluded. The strict run follows a whitespace-only edit.

| Command arguments | Capture | Exit |
| --- | --- | --- |
| `tree` | [Registered and excluded paths](../../cli/tests/fixtures/cli-v1/tree.ndjson) | 0 |
| `stats --by-scene` | [Active word counts](../../cli/tests/fixtures/cli-v1/stats.ndjson) | 0 |
| `build odt --export-profile odt --strict` | [Full publication](../../cli/tests/fixtures/cli-v1/full.ndjson) | 0 |
| `build odt --scene "manuscript/part-one/chapter-one/café two.txt"` | [Partial publication](../../cli/tests/fixtures/cli-v1/partial.ndjson) | 0 |
| `validate --export-profile odt --strict` | [Strict failure](../../cli/tests/fixtures/cli-v1/strict.ndjson) | 1 |

The following excerpts are from separate streams. The inherited setting appears on the scene.

```jsonl
{"command":"tree","effective_enabled":false,"enabled":false,"event":"tree_node","kind":"chapter","label":"draft","number":null,"parent":"manuscript/part-one","path":"manuscript/part-one/draft","seq":9,"v":1}
{"command":"tree","effective_enabled":false,"enabled":true,"event":"tree_node","kind":"scene","label":"draft.txt","number":null,"parent":"manuscript/part-one/draft","path":"manuscript/part-one/draft/draft.txt","seq":10,"v":1}
```

The opening tag after `é🦀` starts at byte 6 and scalar column 3.

```jsonl
{"code":"W0202","command":"validate","event":"diagnostic","file":"manuscript/part-one/chapter-one/scene-one.txt","message":"[emphasis] contains only whitespace","seq":5,"severity":"warning","span":{"end_byte":16,"end_column":13,"end_line":1,"start_byte":6,"start_column":3,"start_line":1},"v":1}
```

The partial artifact is followed by the terminal event.

```jsonl
{"command":"build","event":"artifact","export_profile":"odt","partial":true,"path":"build/odt-partial-fa5242db032f3eeb.odt","seq":17,"target":"odt","v":1}
{"command":"build","errors":0,"event":"operation_finished","exit_code":0,"infos":2,"seq":18,"success":true,"v":1,"warnings":0}
```

## Example

Run `rustaaja-cli --format ndjson --project examples/wanderers-journal-2 validate` from the repository root.

```jsonl
{"command":"validate","event":"operation_started","project":"examples/wanderers-journal-2","seq":1,"target":null,"v":1}
{"command":"validate","event":"phase_started","phase":"load","seq":2,"v":1}
{"command":"validate","event":"phase_finished","phase":"load","seq":3,"success":true,"v":1}
{"command":"validate","event":"phase_started","phase":"parse","seq":4,"v":1}
{"command":"validate","event":"phase_finished","phase":"parse","seq":5,"success":true,"v":1}
{"command":"validate","event":"phase_started","phase":"validate","seq":6,"v":1}
{"backmatter":2,"chapters":23,"command":"validate","event":"phase_finished","excluded":0,"parts":3,"phase":"validate","profiles":0,"scenes":60,"scope":"structure","seq":7,"success":true,"v":1}
{"command":"validate","errors":0,"event":"operation_finished","exit_code":0,"infos":0,"seq":8,"success":true,"v":1,"warnings":0}
```
