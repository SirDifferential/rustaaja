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
