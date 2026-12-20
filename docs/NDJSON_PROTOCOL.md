# NDJSON protocol v1

--format ndjson writes UTF-8, exactly one JSON object per line, newline terminated, no BOM, no progress ANSI or external logs on stdout. JSON serializer escapes embedded line breaks. Flush promptly; stderr carries human logs and subprocess diagnostics. Schema version independently fixed at 1 for initial development. Every record has v:1, event (string), seq (integer starting 1, strictly increments), command (init/validate/tree/stats/build/clean or null). Unknown event types/fields ignorable; clients must treat missing terminal record or nonzero exit as failure. Never imply success before validated publication.

The `command` key is always present. Use `"command": null` on every record only when the command is missing or unknown. Emit `E0401` and exit 2. A recognized command retains its name even when its arguments are invalid. A valid invocation awaiting implementation emits `E0902` and exits 4. Both failures include the normal start and terminal records.

| event | Required additional keys |
|---|---|
| operation_started | project: string; target: string or null (all allowed) |
| phase_started / phase_finished | phase: string; finished also success: bool |
| diagnostic | severity: info/warning/error; code, message: strings; file: string or null; span: object or null; optional related array of {file,span,message} |
| excluded | path: string, kind: scene/chapter/part/file |
| tree_node | path: string, parent: string or null, kind: part/chapter/scene/backmatter, label: string, number: integer or null |
| stats_row | path: string or null, kind: manuscript/dedication/backmatter/total/chapter/scene, words: nonnegative integer |
| artifact | target: epub/odt/pdf, export_profile: string, path: string, partial: bool (only after successful publication) |
| removed | path: string |
| initialized | project: string |
| operation_finished | success: bool, exit_code: integer, errors, warnings, infos: integer |

Span object: start_byte,end_byte,start_line,start_column,end_line,end_column per model. Empty/non-file diagnostics use null. Strict-mode warning count remains warning, result false. Excluded repeated as I0101 diagnostic plus excluded event or use excluded event counted as info (choose single policy: emit both, increment infos only for diagnostic). Phase names: load, validate, parse, resolve, export_epub, export_odt, export_pdf, verify, publish, clean; emit only applicable phases. Not percentage progress. Operation_started then matching phase records where possible, diagnostic/results streamed; operation_finished exactly once for normal execution including handled argument failure when NDJSON recognized. --help/--version exempt and human-readable; document this for clients. Terminal record emitted before process exits, code must match. OS crash/signal may omit final line.

```json
{"v":1,"seq":1,"command":"build","event":"operation_started","project":".","target":"epub"}
{"v":1,"seq":2,"command":"build","event":"phase_started","phase":"validate"}
{"v":1,"seq":3,"command":"build","event":"phase_finished","phase":"validate","success":true}
{"v":1,"seq":4,"command":"build","event":"artifact","target":"epub","export_profile":"epub","path":"build/epub.epub","partial":false}
{"v":1,"seq":5,"command":"build","event":"operation_finished","success":true,"exit_code":0,"errors":0,"warnings":0,"infos":0}
```

Example shortened; real build includes applicable phases. No private manuscript text in routine events; diagnostics may include tag names and paths, not full scene excerpts by default NDJSON. Future GUI handles process cancellation, refresh by rerunning commands, and direct file edits. No persistent RPC server.
