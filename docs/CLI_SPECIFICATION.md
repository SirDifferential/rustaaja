# CLI v1

Executable novel. Global flags accepted before subcommand: --project PATH (default current directory, search upwards for book.toml except init), --format human|ndjson (default human); also allow --format after subcommand as in examples. --help, --version. No Git. All paths printed relative to project unless init or outside-path error. No interactive prompts. Use stderr for human errors/logs, stdout for human results or NDJSON exclusively. No color when non-TTY.

```text
novel init DIRECTORY
novel validate [--strict] [--export-profile NAME | --all-export-profiles]
novel tree
novel stats [--by-chapter | --by-scene]
novel build epub|odt|pdf|all [--export-profile NAME] [--strict]
    [--chapters LIST | --part PATH ... | --chapter PATH ... | --scene PATH ...]
novel clean
```

Selectors: --chapters comma-separated positive decimal numbers and inclusive ascending ranges, e.g. 1,3,7-10. No spaces required; reject unknown endpoints, reversed ranges, invalid tokens. --part PATH e.g. manuscript/part-one; --chapter PATH e.g. manuscript/part-one/interlude; --scene PATH e.g. manuscript/part-one/arrival/opening.txt. Repeat same selector to form union; different selector kinds mutually exclusive in v1. Select exact registered canonical path only, not glob/regex/name. See DOCUMENT_MODEL.md for range/heading semantics. Partial output applies to every target in build all. --strict treats validation warnings as errors for exit/outcome but retains original severity; informational excluded files never fail. No build command modifies source.

- init creates project in nonexistent or empty directory only; refuse overwrite. Write schema 1 and sample starter structure (one part/chapter/scene, empty scene warning), registry, EPUB/ODT/paperback export profiles, assets dirs and .gitignore ignoring /build/. Print profile explicitly incomplete pending font and ISBN. Fail safely on I/O; no Git init.
- validate loads project and all active content. Optional single or all export profile checks; report counts, excluded files and diagnostics. Missing print ISBN/font is a profile error when PDF profile validated.
- tree lists complete manifest in order including scene paths, computed titles/numbers and excluded paths; structural errors fail, no markup parsing required.
- stats validates active project; totals + optional per-chapter or per-scene rows, source path, count; dedication/backmatter separately; counts as in model contract.
- build chooses default export profile epub/odt/paperback by target unless --export-profile specified (must match target). all builds three defaults; --export-profile with all is argument error. Validate all staged outputs before any final publish. No best-effort partial successes; if publication itself fails report actual committed paths.
- clean only removes known generated files/staging in build/ owned by compiler using a generated ownership manifest (build/.novel-outputs.json) and lock. Refuse unrecognized directory/paths; never recurse outside build, never remove unrelated files. No output deletion until all targets checked for symlinks. No-op if build/ missing. Report removed paths. Stale staging/locks: explicit safe cleanup instructions (manual if lock ownership uncertain). No --force.
- Output path build/<export-profile>.epub|odt|pdf for full; partial build/<export-profile>-partial-<stable selection fingerprint>.<ext> to avoid replacing full artifacts. Fingerprint canonical sorted book-order paths and target/profile key, e.g. SHA-256 first 16 hex with collision detection. Record selection in output ownership manifest. No user-supplied arbitrary output path in v1.

## Exit codes

0 success (warnings allowed unless strict), 1 project/config/validation failure, 2 invalid args/selectors, 3 export/validator/external tool failure, 4 filesystem/environment/lock/missing dependency or command awaiting implementation, 5 internal error. Invalid/unknown profile is 1; selector not found 2 after project structure valid. Signal termination may return OS code and no terminal event. No panic for invalid user input.

## Diagnostic namespace (initial stable codes)

I0101 out-of-build path; E0101 malformed/unknown TOML, E0102 unsupported schema, E0103 invalid/missing path, E0104 duplicate node, E0105 empty required container, E0106 path escape or symlink; W0101 empty scene, W0102 all-empty chapter; E0201 invalid UTF-8/control, W0201 single newline, E0202 unknown tag, E0203 unclosed tag, E0204 mismatched nesting, E0205 invalid escape/attribute/directive/boundary; E0301 missing style, E0302 invalid or unsupported property, E0303 missing/invalid asset or glyph, E0304 missing ISBN, E0305 no renderable content, E0306 unavailable typography transform; E0401 selection/args, E0501 backend failed, E0502 artifact invalid, E0601 I/O, E0602 dependency missing, E0603 lock/conflict, E0901 internal, E0902 recognized command awaiting implementation in a development build. Extend without renumbering.
