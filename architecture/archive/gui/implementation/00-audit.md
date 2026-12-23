# GUI-00 — rustaaja compatibility audit

**2026-12-22 · Approved. See [CLI-01](cli-01-enabled.md) for subsequent changes.** Audited local `main` at `8e44949f5050454b299d9cf38c53b7d042563131` with a clean tracked working tree. This report and the additive GUI specification are the first changes. No compiler behavior, published schema or CLI contract changed.

## Decisions and release coordination

The author chose **rustaaja** as the product and desktop executable and **rustaaja-cli** as the compiler executable. The audited binary is still `novel 0.1.0` at `target/debug/novel`. Neither the GUI nor the new CLI name exists in this revision. Use the commands below for reproducing this audit only.

The [release review](../../../verification.md) identifies a candidate, with project schema 1 and independent NDJSON version 1 both unfrozen. There is no local release tag. The original CLI supports the GUI's process boundary. Enabled entries, image substitution, the whitespace diagnostic and process cancellation need decisions before implementation.

**Recommended sequence**

1. Accept this audit and the decisions below. Before a stable release, give Cargo an explicit `rustaaja-cli` binary target at `src/main.rs`, keep the internal Rust library name `novel`, and update clap, executable discovery, integration test binary paths, build instructions, examples and packaging together. Reserve `rustaaja` for the GUI. No second CLI alias or runtime Git calls. Preserve project filenames, profile names and existing `.novel-outputs.json` ownership so prior artifacts can still be cleaned.
2. Keep schema 1 for the two optional TOML additions and protocol 1 for additive tree fields. Omitted values retain existing behavior. Older strict readers reject new keys, even when explicitly true. A successful v1 handshake alone does not establish support. Pair the GUI with the amended binary and check the new fields on a valid tree before enabling affected operations. On an invalid tree, compatibility remains unconfirmed. Keep repair available. No migrations or version bumps. If the contracts freeze first, stop and revisit compatibility.
3. Review each [roadmap](../../../gui/ROADMAP.md) milestone separately. Start with [CLI-01](../../tasks/gui/CLI_01_ENABLED.md) after approval, then CLI-02, CLI-03 and CLI-04. Update CLI docs, examples and regression tests in the same change as each accepted amendment. Rerun release verification before freezing either contract. The Qt feasibility gate precedes application implementation.

## Current interface

The [CLI reference](../../../cli/CLI_SPECIFICATION.md), [protocol](../../../cli/NDJSON_PROTOCOL.md), [project format](../../../cli/PROJECT_FORMAT.md) and [markup grammar](../../../cli/MARKUP_LANGUAGE.md) agree with the following observations from [argument parsing](../../../../cli/src/args.rs), [routing](../../../../cli/src/main.rs), [event emission](../../../../cli/src/output.rs) and synthetic runs.

| Operation | Behavior and client implications |
| --- | --- |
| Discovery | Use explicit argv with a canonical working directory and `--project ROOT --format ndjson` before the command. Verify a selected root contains its own book file because discovery can climb to an ancestor. For creation use `--format ndjson init DIRECTORY` on an empty or new directory. The starter has an empty scene warning, three profiles and an incomplete paperback setup. Help and version are human-readable. |
| Tree | `tree` reads book, structure, registry and structural paths. It skips scene markup and profiles. Nodes have project-relative path, parent, kind, label and nullable number. Decimal tree labels are independent of export-specific headings. Back matter is a separate chapter kind. Dedication is a separate optional file, not a tree node. Unregistered paths give `excluded` and `I0101`, counted once. |
| Validation | `validate` parses registered scenes and dedication. Use `--export-profile NAME` for the chosen profile or `--all-export-profiles` for all. No selector. The final validation phase summary has counts and scope `structure` even after parsing. There is no positive per-file event. Silence for an individual file does not establish success. |
| Statistics | `stats --by-scene` reports individual scene paths, then manuscript, dedication, backmatter and total. Dedication has its own row, with null path when absent. `--by-chapter` is mutually exclusive. Malformed active prose can prevent all rows. |
| Build | `build epub`, `build odt`, `build pdf` default to `epub`, `odt`, `paperback`. Discover files under `export-profiles/`, using ASCII slug stems and their parsed targets. A single build accepts `--export-profile NAME`. A target mismatch gives E0302. `build all` uses only the three defaults. Both validation and build accept `--strict`. |
| Output | Full builds publish reflowable EPUB 3, editable ODF 1.3 text and PDF 1.7 interiors as `build/<profile>.<ext>`. Partial names contain `-partial-` and a 16-hex fingerprint. Use the artifact event, never predict the path. There is no arbitrary destination switch. `clean` is project-wide. |

### Repair and validation status

[Loading](../../../../cli/src/project/load.rs) rejects unknown fields. Broken TOML failed during load with E0101. Schema 2 failed with E0102. A missing scene failed during structural validation with E0103. An empty chapter failed with E0105. No nodes were emitted in these cases. Malformed prose still allowed a successful tree. Validate without a profile or with an unrelated good profile succeeded alongside a broken custom profile. Selecting that broken profile failed. The starter's all-profile check failed for missing print ISBN and fonts.

Open known schema 1 projects in repair mode even on failure. Show a stale last safe tree if available, plus a confined physical browser and raw configuration access. Refuse symlinks, hard-link aliases, lossy decoding and unsafe structural actions. Allow creating the children of a well-typed but temporarily empty container. Keep unsupported schema versions read-only. Missing or incompatible CLI disables build. Local repair cannot establish compiler validity.

### Selection and publication

- [Selection](../../../../cli/src/compiler/selection.rs) accepts one kind. Repeat `--scene`, `--chapter` or `--part` with exact narrative paths. A reversed, duplicated scene list resolved once in manifest order. Mixed kinds, unknown numbers, **Other files** and back matter selectors gave E0401. `--chapters 1-2` includes intervening unnumbered chapters. A filter naming the entire narrative still means partial, without parts, front matter, visible TOC or back matter. Partial EPUB retains navigation. Full mode sends no selector. Reject zero checked leaves.
- A malformed unselected active scene stopped a partial build with E0202 before publication. [Profile checking](../../../../cli/src/project/load.rs) checks used styles, resources, fonts and print coverage across active material. A profile validation success is not a PDF layout or resolution proof. Full validation of the small fixture passed, then full PDF failed E0303 at 41.2 ppi. Chapter 3 alone reached the 24-page minimum check and failed E0502 instead.
- Save dirty buffers first, freeze mutations and suspend writes while building. [Staging](../../../../cli/src/stage.rs) uses a nonblocking exclusive flock on the build directory, separate from GUI ownership of a canonical project. The lock covers staging through publication and cleanup, not all reads. A concurrent clean during verification failed E0603. The version-1 manifest records target, profile and ordered selection or null. Unknown entries prevent cleanup. Never edit it, move the artifact or remove stale staging from the GUI.
- [Read tracking](../../../../cli/src/project/fs.rs) compares device, inode and ctime including nanoseconds for watched files and tracks absence. Rewriting the scene during a delayed ODT check gave E0603 before publication. Missing xmllint gave E0602 and a failing validator gave E0502. All preserved the prior ODT bytes. This is not a project-wide snapshot. External races remain possible. Invalidate stale diagnostics and withhold automatic copying if the build revision changed.
- All targets verify before the first rename. Renames are atomic per file. A late failure can still emit an artifact for a committed file. Require a complete valid stream, matching successful terminal and normal zero process exit, expected target, profile, partial flag and a regular confined artifact. Atomically copy to the confirmed Save As destination outside managed paths. On copy failure keep the built file for retry.

## Amendment decisions requested

The [desired features](../../../gui/CLI_AMENDMENTS.md) are recorded in the supplied specification. The following precise semantics are recommendations awaiting approval.

### CLI-01 enabled entries

[Structure types](../../../../cli/src/project/mod.rs) have no stored or effective enabled fields. Probes with `enabled=false` on a part, narrative chapter, back matter chapter and expanded scene each failed E0101. Header and page-number settings named enabled have unrelated meanings.

- Add optional boolean `enabled` default true to those four entry forms. String scenes imply true. Effective state is the conjunction of stored state and all ancestors. Keep physical paths, order, titles, separators and descendant choices unchanged. Dedication stays profile-controlled.
- Validate types, names, duplicates and physical paths even when disabled. Permit an empty effectively disabled container. Require at least one active scene per active chapter and one active chapter per active part. Keep the existing nonempty manifest requirement. Recommend allowing all registered parts to be disabled for editing, with zero active narrative stats and E0305 on export. Reject explicit disabled selectors with E0401.
- Filter disabled entries before parsing, numbering, style and asset collection, statistics, navigation and selection. Suppress the sole effective part heading. Disabled chapters have null number. Disabled scenes do not interrupt adjacency. An omitted *active* scene still creates a selection gap using the default separator.
- Add non-null booleans `enabled` and `effective_enabled` to every `tree_node`. Retain all registered nodes. Recommend I0102 once per explicitly disabled entry on inventory-reporting commands, including inherited state only in the tree. Count it once as information. Keep `excluded` and I0101 exclusive to unregistered paths. Preserve existing inventory counts as registered counts and derive active counts from effective flags. Test nested re-enable, disabled malformed vs missing files, legacy outputs and strict handling.

### CLI-02 image overrides

A selected profile with `[image_overrides]` failed E0101. [Current resolution](../../../../cli/src/compiler/text.rs) collects the original image source. Add an optional empty-by-default map of quoted canonical `assets/images/…` paths to replacement paths. Validate every selected profile mapping, including unused entries. Reject duplicate keys, aliases, traversal, missing or unsupported files and chains, including self-maps and cycles. Allow several originals to use one final file.

Keep base validation of each active source. Substitute once for scene directives, including active back matter and dedication, retaining the original path for diagnostics. Keep alt, caption, width, layout and crop. Leave direct cover, separator and font references unchanged. Validate the resolved image at [actual placement](../../../../cli/src/pdf/plan.rs) and package only selected resolved assets unless an original is independently needed. No fallback or automatic conversion.

**Compatibility choice.** Today effective PPI is checked during export of selected placements. Apply the new early target-specific check to mapped active placements, including unselected ones, during selected-profile validation and resolution. Share placement math, avoid duplicate warnings and retain existing behavior for unmapped images. Broadening early PPI checks to every unchanged profile would break the successful small-fixture validation described above. Test both outcomes and inspect image bytes in all three outputs.

### CLI-03 whitespace diagnostics

[Inline closure](../../../../cli/src/markup/parser.rs) tests normalized children. In `A[emphasis]…[/emphasis]B`, an empty body, two spaces or a tab each produced E0205. NBSP, nested NBSP and punctuation passed strict validation without a style warning. W0201 already denotes a collapsed newline. There is no whitespace-only style warning.

Recommend **W0202** once at each offending opening tag, based on the original nonempty decoded text before trimming or collapsing. Use Rust Unicode whitespace classification, including NBSP. Propagate child text presence and non-whitespace to parents. Keep E0205 for genuinely empty tags and existing structural errors. Preserve paragraph whitespace rules and avoid emitting an empty styled run when text trims away. Escaped visible punctuation, combining marks and letters are meaningful. Skip disabled text. Ordinary validation warns and strict validation exits 1. This intentionally changes the current rejection of ASCII whitespace. Test leading, trailing, nested, tab, NBSP, protected text and invalid boundaries.

### CLI-04 protocol and processes

- Keep NDJSON 1 and existing flags. Recommend **no per-scene event** initially. Only a successful whole validation at the exact saved generation, profile and strict setting can mark active, warning-free scenes green. A file warning is yellow, error red, unchecked or stale neutral and disabled dim. With failed or incomplete validation never infer success for silent scenes. Do not use tree, stats, artifact or a phase completion alone as proof. Keep project-level failures visible.
- Launch asynchronously with explicit argv and separate stderr. Buffer UTF-8 by newline, accept CRLF, bound memory and reject truncated, invalid, out-of-order or incompatible streams. Check command, v=1, seq starting at 1, start and terminal exactly once, exit agreement and generation. Ignore unknown compatible fields and events. Missing or unknown commands use null and E0401. Unknown options on a known command preserve its name. Exit codes observed were 0 success, 1 invalid content/profile or strict warning, 2 arguments/selection, 3 export/verification and 4 dependency, I/O or conflict. Code 5 is reserved and was not forced.
- **Cancellation risk confirmed.** A synthetic xmllint stand-in slept inside a dedicated test session. SIGTERM to the CLI alone ended it by signal during verify with no terminal event. The child survived in the same process group. The test stopped that isolated group. The previous ODT survived and one stale staging directory caused clean to refuse with E0603. Use a private process group/session per job on Linux. Verify group ownership, signal the group, escalate after timeout even if the leader exited, and wait for cleanup before allowing writes. Never signal the GUI's group. If descendants detach, surface the limitation. No CLI cancellation API proposed. Test this in the Qt client.
- **Argument size confirmed.** `getconf ARG_MAX` returned 2,097,152 here. An oversized repeated synthetic argv failed before exec with E2BIG and no events. Environment size and platform limits vary. Deduplicate and use one exact coarser selector kind where equivalent. Otherwise report an actionable launch failure. Do not silently build the whole project, split outputs, rewrite the manifest or add a selection-file protocol without demonstrated need.

## GUI defaults for confirmation

| Area | Recommended default |
| --- | --- |
| Application | Same repository, independent `gui/` CMake project. One process and native window per canonical root, Qt 6 Widgets and C++20, Wayland first. Dark interface, black editor, green prose, installed Sitka Text or an explicit fallback. |
| Files | Disabled nodes stay registered at their original paths. Physical `other-files/` is optional and created on first use. Search active and disabled registered prose, dedication and back matter by default. **Other files** and unregistered candidates require opt-in. Assets stay separate. |
| History | Text-only undo, 10,000 steps per document and roughly 256 MiB across buffers. No structural undo. Autosave every 120 seconds. |
| Authorship | Signed net local prose edits, including disabled registered prose, back matter and dedication. Undo, redo and discard adjust the delta. Subtract permanent GUI manuscript deletions. Ignore moves, toggles, imports, **Other files**, external reloads and saves. Mark unreliable counts pending. |
| Counting | [CLI stats](../../../../cli/src/compiler/stats.rs) join inline text per paragraph before typography, replace hard breaks with spaces and count libunistring word segments containing an alphanumeric scalar. Ignore tags, captions and headings. Compare local counts against saved CLI fixtures. Deduplicate active leaves for tree totals. Partial builds count narrative only. |
| Time | Store version 1 and nonnegative `total_open_ms` in `.rustaaja-gui/stats.toml`. Include idle and minimized time, prefer excluding suspend. Checkpoint every 120 seconds and on close. Recommend documenting the project ignore rule `/.rustaaja-gui/` for existing projects. Current init ignores only `/build/`. No Git operations or automatic edits of existing ignore files. |

## Evidence

Ubuntu 24.04.5 x86-64, Rust and Cargo 1.85.0, g++ 13.3.0. No `novel` on PATH. The local binary and installed publishing tools passed the backend suite with Typst 0.15.1, qpdf 11.9.0, Poppler 24.02.0, EPUBCheck 5.2.1 and LibreOffice Writer 24.2.7.2. See [tool requirements](../../../../README.md#export-dependencies) and [tested versions](../../../verification.md). No downloads. No CMake, CTest, qmake6 or Qt6Widgets/Qt6Test pkg-config modules detected. Neither Wayland nor X11 session variables were set. Fontconfig substituted DejaVu Sans for Sitka Text. No C++ TOML library was selected. CMake, Qt Test, editor, IME, DPI and Wayland checks belong to later gates and were not run.

```sh
git rev-parse HEAD
cargo fmt --all -- --check
cargo clippy --locked --offline --all-targets -- -D warnings
cargo build --locked --offline
cargo test --locked --offline
target/debug/novel --version
getconf ARG_MAX
pkg-config --modversion Qt6Widgets Qt6Test
fc-match 'Sitka Text'
```

Formatting, lint, build and **75 tests passed**, including [CLI routing](../../../../cli/tests/cli.rs), [project validation](../../../../cli/tests/project.rs), [selection](../../../../cli/tests/compiler.rs), [failure injection and cleanup](../../../../cli/tests/integration.rs), [overlapping builds](../../../../cli/tests/epub.rs), [Writer](../../../../cli/tests/odt.rs) and [print](../../../../cli/tests/pdf.rs). All 145 local Markdown links resolved. The four complete event streams and two diagnostic excerpts below reproduced byte for byte in a second disposable project. Only synthetic projects were used for these captures. No private inputs or artifacts are included.

### Rebuilt sandbox verification — 2026-12-22

The rebuilt container supersedes the earlier missing-tool findings. Qt 6.4.2 (Widgets, Test, SVG, qmake6), CMake/CTest 3.28.3, Ninja 1.11.1, GCC 13.3.0, clang-format 18.1.3, toml++ 3.4.0, libunistring development headers 1.1 and Weston 13.0.0 are available.

```sh
check-qt-toolchain
with-headless-wayland check-qt-toolchain
QT_QPA_PLATFORM=xcb xvfb-run -a check-qt-toolchain
cargo build --locked --offline
target/debug/novel --version
```

All three C++20 builds and CTest runs passed. Each verified its requested Qt platform, automatic moc, keyboard input in QPlainTextEdit, PNG and JPEG support, SVG parsing and TOML parsing. The offline Rust build passed and reported `novel 0.1.0`. Fontconfig still substitutes DejaVu Sans for Sitka Text. These headless checks leave real desktop IME, accessibility and mixed-DPI testing for the editor milestone.

### Reproduce the captures

Run from the repository root in Bash. Commands after the directory change use the project as the current directory. The final two probes intentionally exit 1.

```bash
cli="$PWD/target/debug/novel"
work=$(mktemp -d "$PWD/target/gui-audit.XXXXXX")
cd "$work"
"$cli" --format ndjson init book
cd book
scene=manuscript/part-one/chapter-one/scene-one.txt
printf 'Sun[emphasis]rise[/emphasis] 🌙.\n' > "$scene"
printf '[unknown]' > manuscript/part-one/chapter-one/draft.txt
"$cli" --format ndjson tree
"$cli" --format ndjson validate --strict --export-profile odt
"$cli" --format ndjson stats --by-scene
"$cli" --format ndjson build odt --scene "$scene"
printf 'é🌙\r\n\r\nHi [oops]x[/oops]\r\n' > "$scene"
"$cli" --format ndjson validate
printf '[strong]abc[/emphasis]\n' > "$scene"
"$cli" --format ndjson validate
```

### Exact NDJSON

Complete streams below are from the audited executable. The unregistered draft contributes one information record. The single numbered scene was selected explicitly, so its build is partial. `Sun` and `rise` form one word across markup. Offsets in the diagnostic excerpts are half-open UTF-8 bytes and one-based Unicode scalar coordinates. CRLF counts as one newline. A Qt client needs revision-specific conversion to UTF-16 and projected positions.

#### Tree

```jsonl
{"command":"tree","event":"operation_started","project":".","seq":1,"target":null,"v":1}
{"command":"tree","event":"phase_started","phase":"load","seq":2,"v":1}
{"command":"tree","event":"phase_finished","phase":"load","seq":3,"success":true,"v":1}
{"command":"tree","event":"phase_started","phase":"validate","seq":4,"v":1}
{"command":"tree","event":"tree_node","kind":"part","label":"Part One","number":null,"parent":null,"path":"manuscript/part-one","seq":5,"v":1}
{"command":"tree","event":"tree_node","kind":"chapter","label":"Chapter 1","number":1,"parent":"manuscript/part-one","path":"manuscript/part-one/chapter-one","seq":6,"v":1}
{"command":"tree","event":"tree_node","kind":"scene","label":"scene-one.txt","number":null,"parent":"manuscript/part-one/chapter-one","path":"manuscript/part-one/chapter-one/scene-one.txt","seq":7,"v":1}
{"command":"tree","event":"excluded","kind":"scene","path":"manuscript/part-one/chapter-one/draft.txt","seq":8,"v":1}
{"code":"I0101","command":"tree","event":"diagnostic","file":"manuscript/part-one/chapter-one/draft.txt","message":"excluded scene","seq":9,"severity":"info","span":null,"v":1}
{"backmatter":0,"chapters":1,"command":"tree","event":"phase_finished","excluded":1,"parts":1,"phase":"validate","profiles":0,"scenes":1,"scope":"structure","seq":10,"success":true,"v":1}
{"command":"tree","errors":0,"event":"operation_finished","exit_code":0,"infos":1,"seq":11,"success":true,"v":1,"warnings":0}
```

#### Selected profile validation

```jsonl
{"command":"validate","event":"operation_started","project":".","seq":1,"target":null,"v":1}
{"command":"validate","event":"phase_started","phase":"load","seq":2,"v":1}
{"command":"validate","event":"phase_finished","phase":"load","seq":3,"success":true,"v":1}
{"command":"validate","event":"phase_started","phase":"parse","seq":4,"v":1}
{"command":"validate","event":"phase_finished","phase":"parse","seq":5,"success":true,"v":1}
{"command":"validate","event":"phase_started","phase":"validate","seq":6,"v":1}
{"command":"validate","event":"excluded","kind":"scene","path":"manuscript/part-one/chapter-one/draft.txt","seq":7,"v":1}
{"code":"I0101","command":"validate","event":"diagnostic","file":"manuscript/part-one/chapter-one/draft.txt","message":"excluded scene","seq":8,"severity":"info","span":null,"v":1}
{"backmatter":0,"chapters":1,"command":"validate","event":"phase_finished","excluded":1,"parts":1,"phase":"validate","profiles":1,"scenes":1,"scope":"structure","seq":9,"success":true,"v":1}
{"command":"validate","errors":0,"event":"operation_finished","exit_code":0,"infos":1,"seq":10,"success":true,"v":1,"warnings":0}
```

#### Scene statistics

```jsonl
{"command":"stats","event":"operation_started","project":".","seq":1,"target":null,"v":1}
{"command":"stats","event":"phase_started","phase":"load","seq":2,"v":1}
{"command":"stats","event":"phase_finished","phase":"load","seq":3,"success":true,"v":1}
{"command":"stats","event":"phase_started","phase":"parse","seq":4,"v":1}
{"command":"stats","event":"phase_finished","phase":"parse","seq":5,"success":true,"v":1}
{"command":"stats","event":"phase_started","phase":"validate","seq":6,"v":1}
{"command":"stats","event":"excluded","kind":"scene","path":"manuscript/part-one/chapter-one/draft.txt","seq":7,"v":1}
{"code":"I0101","command":"stats","event":"diagnostic","file":"manuscript/part-one/chapter-one/draft.txt","message":"excluded scene","seq":8,"severity":"info","span":null,"v":1}
{"backmatter":0,"chapters":1,"command":"stats","event":"phase_finished","excluded":1,"parts":1,"phase":"validate","profiles":0,"scenes":1,"scope":"structure","seq":9,"success":true,"v":1}
{"command":"stats","event":"stats_row","kind":"scene","path":"manuscript/part-one/chapter-one/scene-one.txt","seq":10,"v":1,"words":1}
{"command":"stats","event":"stats_row","kind":"manuscript","path":null,"seq":11,"v":1,"words":1}
{"command":"stats","event":"stats_row","kind":"dedication","path":null,"seq":12,"v":1,"words":0}
{"command":"stats","event":"stats_row","kind":"backmatter","path":null,"seq":13,"v":1,"words":0}
{"command":"stats","event":"stats_row","kind":"total","path":null,"seq":14,"v":1,"words":1}
{"command":"stats","errors":0,"event":"operation_finished","exit_code":0,"infos":1,"seq":15,"success":true,"v":1,"warnings":0}
```

#### Partial ODT

```jsonl
{"command":"build","event":"operation_started","project":".","seq":1,"target":"odt","v":1}
{"command":"build","event":"phase_started","phase":"load","seq":2,"v":1}
{"command":"build","event":"phase_finished","phase":"load","seq":3,"success":true,"v":1}
{"command":"build","event":"phase_started","phase":"parse","seq":4,"v":1}
{"command":"build","event":"excluded","kind":"scene","path":"manuscript/part-one/chapter-one/draft.txt","seq":5,"v":1}
{"code":"I0101","command":"build","event":"diagnostic","file":"manuscript/part-one/chapter-one/draft.txt","message":"excluded scene","seq":6,"severity":"info","span":null,"v":1}
{"command":"build","event":"phase_finished","phase":"parse","seq":7,"success":true,"v":1}
{"command":"build","event":"phase_started","phase":"resolve","seq":8,"v":1}
{"command":"build","event":"phase_finished","phase":"resolve","seq":9,"success":true,"v":1}
{"command":"build","event":"phase_started","phase":"export_odt","seq":10,"v":1}
{"command":"build","event":"phase_finished","phase":"export_odt","seq":11,"success":true,"v":1}
{"command":"build","event":"phase_started","phase":"verify","seq":12,"v":1}
{"command":"build","event":"phase_finished","phase":"verify","seq":13,"success":true,"v":1}
{"command":"build","event":"phase_started","phase":"publish","seq":14,"v":1}
{"command":"build","event":"phase_finished","phase":"publish","seq":15,"success":true,"v":1}
{"command":"build","event":"artifact","export_profile":"odt","partial":true,"path":"build/odt-partial-a65bf918fe8f58cf.odt","seq":16,"target":"odt","v":1}
{"command":"build","errors":0,"event":"operation_finished","exit_code":0,"infos":1,"seq":17,"success":true,"v":1,"warnings":0}
```

#### Diagnostic excerpts

Only the matching records are shown for the final two commands.

```jsonl
{"code":"E0202","command":"validate","event":"diagnostic","file":"manuscript/part-one/chapter-one/scene-one.txt","message":"unknown tag [oops]","seq":5,"severity":"error","span":{"end_byte":19,"end_column":10,"end_line":3,"start_byte":13,"start_column":4,"start_line":3},"v":1}
{"code":"E0204","command":"validate","event":"diagnostic","file":"manuscript/part-one/chapter-one/scene-one.txt","message":"expected [/strong] before this closing tag","related":[{"file":"manuscript/part-one/chapter-one/scene-one.txt","message":"[strong] opened here","span":{"end_byte":8,"end_column":9,"end_line":1,"start_byte":0,"start_column":1,"start_line":1}}],"seq":5,"severity":"error","span":{"end_byte":22,"end_column":23,"end_line":1,"start_byte":11,"start_column":12,"start_line":1},"v":1}
```
