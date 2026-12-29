# CLI reference

`rustaaja-cli` searches the current directory and its parents for `book.toml`, except during initialization. To start elsewhere, place `--project PATH` before the command. Use `--format human` (default) or `--format ndjson` before or after the command. Run `rustaaja-cli --help`, `rustaaja-cli build --help` or `rustaaja-cli --version` for local information.

```text
rustaaja-cli init DIRECTORY
rustaaja-cli validate [--strict] [--export-profile NAME | --all-export-profiles]
rustaaja-cli tree
rustaaja-cli stats [--by-chapter | --by-scene]
rustaaja-cli build epub|odt|pdf|all [--export-profile NAME] [--strict]
    [--chapters LIST | --part PATH ... | --chapter PATH ... | --scene PATH ...]
rustaaja-cli clean
```

## Diagnostics test

`rustaaja-cli --test-crash` deliberately panics before project discovery. It accepts no additional arguments and writes no NDJSON events. The packaged CLI exits with status 101. See [local crash diagnostics](../../docs/crash-diagnostics.md) for reviewing the report.

## Commands

| Command | Behavior |
| --- | --- |
| `init` | Creates a starter in an empty or new directory, including three profiles and a Git ignore rule for `build/`. Supply your own print fonts and ISBN. |
| `validate` | Checks structure, active scenes and dedication. Select one profile or all profiles to check export settings too. |
| `tree` | Lists registered paths in manifest order and reports exclusions without parsing prose. |
| `stats` | Counts words before typography changes. Reports dedication and back matter separately. Markup, captions and generated text are excluded. |
| `build` | Compiles an individual format or all three default profiles. All active scenes are validated before selection. |
| `clean` | Removes compiler-owned files under `build/`. See [recovery](../../docs/using-rustaaja.md#generated-files-and-recovery) for interrupted builds and unknown entries. |

With `--strict`, warnings fail validation and block publication. For example, `[emphasis] [/emphasis]` gives [W0202](MARKUP_LANGUAGE.md) at the opening tag. Ordinary validation accepts it. The empty pair `[emphasis][/emphasis]` fails with E0205 in both modes. Disabled entries and unregistered paths are informational. The tree shows both explicit and inherited disabling. Statistics, chapter numbers, navigation and exports include only active entries. See [enabled settings](PROJECT_FORMAT.md#structuretoml). The CLI writes human-readable errors to stderr and results to stdout.

## Selecting content

Use one selection kind per build. Repeat a path option to combine selections. Paths must match active narrative paths exactly. A disabled path fails the entire request with `E0401`, even alongside a valid path. The compiler removes duplicates and keeps book order. For very long lists, deduplicate before launch. The OS may reject oversized argument lists before the compiler starts. Use complete chapters or parts when they select exactly the same scenes. See [process limits](NDJSON_PROTOCOL.md#process-and-publication).

```sh
rustaaja-cli build odt --chapters 1-2
rustaaja-cli build epub --part manuscript/part-one
rustaaja-cli build odt --chapter manuscript/part-one/interlude
rustaaja-cli build epub --scene manuscript/part-one/arrival/opening.txt
```

These examples use [The Lantern Archive](../../examples/example-novel/README.md). Numeric lists such as `1,3,7-10` use positive global chapter numbers. Inclusive ranges include intervening unnumbered chapters. A single number selects only that numbered chapter. Unknown endpoints, reversed ranges and empty selections fail. Selections keep chapter headings and omit visible part headings, front matter, visible contents and back matter.

## Profiles and output

The default profile names are `epub`, `odt` and `paperback`. For one format, use `--export-profile NAME` to select a matching profile without its file extension. With `build all`, the same selection applies to all three defaults. Each profile resolves its own [image overrides](STYLE_SYSTEM.md#image-overrides). Use `validate --all-export-profiles` to check every mapping before building.

Full outputs use `build/<profile>.<extension>`. Selections add `-partial-<fingerprint>` before the extension. Keep `build/.novel-outputs.json` with the outputs. A failed validation leaves previous files intact. If a later rename fails, check the paths already reported as published.

## Exit codes

| Code | Meaning |
| --- | --- |
| 0 | Success |
| 1 | Invalid project, profile or content, or a strict warning |
| 2 | Invalid arguments or selector |
| 3 | Exporter or artifact validation failure |
| 4 | Filesystem, environment, lock or dependency failure, or a reserved development command |
| 5 | Internal error |

## Diagnostic codes

I0101 unregistered path, I0102 explicitly disabled entry; E0101 malformed/unknown TOML, E0102 unsupported schema, E0103 invalid/missing path, E0104 duplicate node, E0105 empty required container, E0106 path escape or symlink; W0101 empty scene, W0102 all-empty chapter; E0201 invalid UTF-8/control, W0201 single newline, W0202 whitespace-only inline style, E0202 unknown tag, E0203 unclosed tag, E0204 mismatched nesting, E0205 invalid escape/attribute/directive/boundary; E0301 missing style, E0302 invalid or unsupported property, E0303 missing/invalid asset or glyph, E0304 missing ISBN, E0305 no renderable content, E0306 unavailable typography transform; E0401 selection/args, E0501 backend failed, E0502 artifact invalid, E0601 I/O, E0602 dependency missing, E0603 lock/conflict, E0901 internal, E0902 recognized command awaiting implementation in a development build.

Exporter warnings include `W0501` for oversized EPUB content, `W0502` for EPUBCheck warnings, `W0503` for an ODT font reference without embedding and `W0504` for print warnings. See [NDJSON](NDJSON_PROTOCOL.md) for machine-readable diagnostics.
