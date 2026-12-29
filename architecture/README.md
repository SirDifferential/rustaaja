# Rustaaja architecture

The project directory is the source of truth. A CLI invocation reads it into memory, performs one operation and exits. A fresh read lets editors, scripts and version control share a project without maintaining a second database or invalidating a cache.

## Repository layout

- [CLI specifications](cli/CLI_SPECIFICATION.md) describe the [project format](cli/PROJECT_FORMAT.md), [markup](cli/MARKUP_LANGUAGE.md), [styles](cli/STYLE_SYSTEM.md), [protocol](cli/NDJSON_PROTOCOL.md) and [exporters](../docs/using-rustaaja.md#reference). The [Rust package](../cli/Cargo.toml) owns the compiler, templates, CLI tests and fixtures. A root Cargo workspace shares one lockfile and preserves root-level Cargo commands.
- [GUI design](gui/DESIGN.md), [project editing](gui/PROJECT_EDITING.md) and the [acceptance matrix](gui/TESTING.md) describe the Qt client. The [implementation reports](archive/gui/implementation/) record the design decisions and tests for each milestone. The [0.1.0 release review](gui/12_RELEASE.md) records verification and author approval.
- [Linux build instructions](../README.md#linux) cover packaging and resetting the build. The [root CMake project](../CMakeLists.txt) lets Cargo track the CLI inputs and CMake track the GUI. A separate Cargo target directory keeps the combined build disposable. The archive includes the launch script, binaries, desktop assets, release notes, [dependency notices](../THIRD_PARTY_NOTICES.txt) and [MIT license](../LICENSE). The launcher uses absolute paths derived from its own location and preserves the caller’s working directory.
- [Export checks](../cmake/Exports.cmake) report build-host tools at configuration time. Keep their version floors aligned with [CLI checks](../cli/src/versions.rs). A deployment host can have different tools. The CLI validates the selected project, profiles and generated files at export time.
- [Proofreading tasks](tasks/proofreading/README.md) track live spelling and opt-in local inference. The [design](PROOFREADING.md) defines the checks, recovery policy and evaluation criteria.
- [Local crash diagnostics](tasks/CRASH_RECOVERY.md) are available in both standard and model-enabled builds. See the [review and sharing guide](../docs/crash-diagnostics.md).

## Release versioning

Every Rustaaja release must follow [Semantic Versioning 2.0.0](https://semver.org/spec/v2.0.0.html) and use the same `MAJOR.MINOR.PATCH` version for the GUI and CLI. Once published, a release is immutable. Publish corrections under a new version.

During initial development (`0.y.z`), public interfaces may change. Document breaking changes in the release notes. Starting with `1.0.0`, choose the highest applicable increment.

| Change | Increment |
| --- | --- |
| Incompatible change to a public interface | Major |
| Backward-compatible feature or deprecation | Minor |
| Backward-compatible bug fix | Patch |

Public interfaces include the documented CLI commands, options and exit codes, NDJSON messages, project files and manuscript markup. The project schema and NDJSON protocol have separate version numbers. A software release does not automatically change either number.

## Client boundary

The [desktop client](../gui/README.md) isolates Qt process control, Linux process groups and NDJSON decoding in separate modules. Each operation owns its parser, timers and output buffers. This keeps callbacks from an obsolete job out of later results. The GUI uses the system toml++ 3.4 parser for read access to TOML source locations and typed values. The [foundation tests](archive/gui/implementation/02-foundation.md) exercise it on the starter manifest. Rewriting entire tables could discard comments and formatting, so future edits must preserve the original source.

User interfaces run `rustaaja-cli --project PATH --format ndjson COMMAND` as a child process. The [CLI](cli/CLI_SPECIFICATION.md) and [NDJSON protocol](cli/NDJSON_PROTOCOL.md) define the integration boundary. No Rust ABI or persistent server is required.

The [desktop shell](archive/gui/implementation/03-windows.md) uses a Linux abstract Unix socket through Qt Network for exclusive local project ownership. The socket also delivers activation requests without publishing manuscript paths or storing lock files in a project. Ownership ends automatically when the last descriptor closes. This is separate from compiler output locking. Each process writes changed preferences through QSettings. A recent-list update requires a fresh read inside a short lock, so it uses a separate atomic QSaveFile alongside the settings.

The [project browser](archive/gui/implementation/04-browser.md) joins two inventories by exact project-relative paths. The local TOML manifest supplies order, headings and enabled flags. A directory scan supplies physical entries, including files outside the manifest. The CLI remains the authority for semantic validation. A broken manifest or failed CLI check must leave local source inspection available. Linux directory descriptors anchor traversal and file reads to the selected root. The viewer lays out only the current document or picture.

The [raw editor](archive/gui/implementation/05-editing.md) keeps UTF-8 source, disk revisions and reversible byte replacements in a per-project document store. The active QTextEdit supplies native input, selection and layout. Its transient UTF-16 offsets map back to source bytes, including CRLF pairs. Highlighting and justification never enter the saved text.

The [semantic editor](archive/gui/implementation/07-semantic.md) maps UTF-16 display positions to UTF-8 source intervals in the active buffer. Ordinary literal typing updates the map in place. Complex operations reparse the proposed bytes and must reproduce the intended visible text before committing one source edit. Word counts use the same GNU libunistring segmentation as the CLI. Qt Concurrent counts unopened selected scenes in batches and discards stale results.

[Find and replace](archive/gui/implementation/08-search.md) searches snapshots of unsaved buffers and disk files. It shares the editor’s source mapping and word boundaries. Workers prepare proposed edits, then the GUI checks revisions, disk contents and undo capacity before applying one change per document.

Project replacement undo records each affected path and its top undo entry’s serial number. This reuses the bounded text history without copying manuscript snapshots. A successful edit, undo or redo anywhere clears the batch, including typing merged into an existing entry. A structural operation also clears it. Before reversing the batch, the editor checks every entry and compares every file on disk with its last saved revision. Saving alone preserves eligibility. The reversal runs synchronously in memory and follows normal autosave rules.

The [style wizard, image insertion and preview](archive/gui/implementation/09-author-tools.md) share the semantic parser. Refactoring uses token offsets and typed TOML comparisons. It stages proposed bytes in memory, checks file and buffer revisions, publishes with atomic file replacements and rolls back earlier writes on failure. Imported artwork uses exclusive creation. The preview builds a temporary read-only Qt document from the selected PDF profile and current scene. It never writes manuscript content or starts a build.

The [build dialog](archive/gui/implementation/10-build.md) takes a temporary selection from active scene leaves. It saves pending edits and holds the project read-only during compiler work and delivery. Saved file identities, timestamps and sizes tie diagnostics to their input generation. Only a successful current whole validation can establish positive scene status. A separate copy step streams the verified CLI artifact to a temporary file beside the requested destination and checks revisions again before atomic replacement.

The [structure editor](archive/gui/implementation/06-structure.md) validates a proposed manifest before applying reversible filesystem operations. It commits the manifest atomically, remaps open documents by path and refreshes the local tree independently of the compiler check. Deletion uses temporary staging beside the original until commit. Rollback covers ordinary failures during the operation. There is no crash journal.

The Linux writer stages a QTemporaryFile in the destination directory via its open descriptor, flushes it, checks the destination again and commits with renameat2. This allows exclusive recreation with RENAME_NOREPLACE when a user explicitly requests it. No in-place write fallback is allowed. Each file commits independently. The project timer uses the same writer and a monotonic clock, advancing its checkpoint only after a successful commit.

A client edits project files directly, saves changes atomically and reruns the relevant command. Use `tree` for structure, `validate` for diagnostics and `stats` for counts. Keep stdout separate from stderr. A missing terminal event or a failed process means the operation did not complete successfully. Paths identify nodes, so renaming a file changes its identity. Source positions refer to the original UTF-8 bytes and Unicode scalar columns. Editors using UTF-16 must translate those offsets.

The product and desktop executable use `rustaaja`. Cargo exposes one compiler binary, `rustaaja-cli`. The internal Rust crate name and existing output ownership file remain unchanged so the executable rename preserves library users and cleanup of earlier builds.

## Registry and active content

The inventory retains both the stored and inherited state of every node. This lets a client restore a branch without overwriting choices below it. Registration checks every path before content processing. The inventory assigns numbers only to active numbered chapters so tree labels, ranges and exports agree. Disabled scenes never enter the parser or interrupt scene adjacency. Selection happens later, after profile validation of all active content. Schema 1 and NDJSON 1 remain in development. Clients should check for both tree fields before enabling writes.

## Compilation

1. [Project loading](../cli/src/project/mod.rs) resolves the root and decodes typed TOML. Directory-relative Linux filesystem operations reject links and traversal. The manifest determines order. Excluded files are listed without parsing their contents.
2. [Markup parsing](../cli/src/markup/parser.rs) reads each active scene independently. Explicit stacks track nested styles and preserve byte and scalar positions. A limit of 256 simultaneous styles bounds recursive processing. Parse errors retain their source locations.
3. [Compilation](../cli/src/compiler/mod.rs) uses global numbers and validates active content before filtering. Selected profiles check every active style and referenced resource. Only selected assets enter each output.
4. The resolved document holds ordered sections, heading anchors, page boundaries, separators, images and text runs. Immutable style contexts retain their parent for relative sizes and nested resets. Each backend receives the same semantic representation.
5. [Staging](../cli/src/stage.rs) isolates each exporter, validates all requested artifacts and then publishes them. External tools receive argument arrays and generated paths. Manuscript text is always data.

## Document decisions

A synopsis or foreword uses a normal titled part with a named unnumbered chapter. Only numbered chapters advance the counter. Back matter uses named chapters with ordered scenes. This keeps one navigation hierarchy for all formats. Each heading is the sole target of its contents entry, including chapters that open with full-page art.

Partial builds preserve original numbering and chapter order. Their contents exclude front matter, visible part headings and back matter. Continuous ranges include intervening unnumbered chapters. Gaps between nonadjacent selected scenes use the profile separator. Redundant page breaks coalesce. URLs remain literal text.

The [inline parser](../cli/src/markup/parser.rs) tracks the end offset of the latest decoded text token containing a non-whitespace scalar. At each matching close, that offset tells whether the style contains meaningful text, including nested text, without rescanning children. Rust Unicode whitespace classification covers nonbreaking spaces. Adjacent opening and closing tags are still empty errors. Keeping this check separate from layout preserves the source span when whitespace collapses or trims away.

[Word counting](../cli/src/compiler/stats.rs) joins adjacent inline runs in each paragraph before Unicode segmentation with GNU libunistring. Counts exclude markup, captions and generated matter. [Typography](../cli/src/compiler/text.rs) can replace dashes and ellipses while preserving escapes and source locations. Automatic quote and apostrophe conversion is deferred because the evaluated approaches could not establish reliable source mapping and handling of multi-paragraph dialogue without inferred corrections.

## Image selection

The parser verifies the canonical image before profile selection. [Profile validation](../cli/src/project/load.rs) checks every explicit mapping and reads replacement dimensions once per distinct file. The [resolver](../cli/src/compiler/text.rs) applies one lookup per scene image and retains the original path for diagnostics. A separate resolver gathers assets for the requested selection so checks outside an excerpt cannot add files to its output.

The PDF content check and [page planner](../cli/src/pdf/plan.rs) share the same crop and in-flow geometry. Measuring mapped placements before selection catches unsuitable alternatives during profile validation. The planner still enforces the minimum and suppresses duplicate low-resolution warnings for those placements. Unmapped images keep their existing export-time checks so older projects retain their validation behavior.

## Export decisions

- [EPUB](../cli/src/epub/mod.rs) uses reflowable XHTML and scoped CSS so normal text inherits reader settings. A soft size threshold splits documents between blocks and reopens nested styles. EPUBCheck verifies the package and references.
- [ODT](../cli/src/odt/mod.rs) preserves editability through named styles deduplicated by resolved properties, one master page and an optional native contents index. Local ODF schemas allow offline validation.
- [PDF](../cli/src/pdf/mod.rs) passes JSON to a fixed Typst program. qpdf and Poppler provide independent checks of document structure and rendered geometry. See [print decisions and layout measurements](print.md).
- Info-ZIP handles archive creation and integrity checks. Generated names, fixed timestamps and stable member order support reproducibility. Tool and font versions still affect output.

## Publication and recovery

A nonblocking Linux directory lock coordinates builds and cleanup. Each build uses private staging directories under `build/` on the destination filesystem. The compiler checks source and output identities before publication, including whether the staging directories moved. Independent writers can still race final checks.

All validators must succeed before the first rename. The compiler installs the ownership manifest first, then renames each artifact atomically. A failure during this sequence can leave some files published. The CLI reports those paths. The manifest may reserve an absent file. Cleanup verifies ownership and checks the whole directory before removing individual files and finally the manifest. See [recovery instructions](../docs/using-rustaaja.md#generated-files-and-recovery).

## Complexity review

The design targets 500k words, 50k words per chapter and 100 scenes per chapter. No corpus of that size was created or timed.

- The scanner traverses the manifest and filesystem with indexed registered paths and sorted directory entries. The lexer advances byte offsets and scalar columns in order. Paragraph processing and word counting work on local blocks. Registry and style lookups add map costs.
- Numeric selection maps chapter numbers to positions, sorts ranges and sweeps the inventory once. For N nodes and R ranges the expected cost is O(N + R log R). Exact paths use hash sets. Resolution visits each chapter's own scenes once per profile. Print coverage separately walks every active scene before selection.
- The parsed book, up to three resolved documents and selected assets consume memory proportional to input and generated data. Each resolved document is released after staging its target. EPUB splits at block boundaries. ZIP packaging buffers generated members. PDF planning and verification also retain JSON structures, page objects and extracted words. Tool data can dominate peak memory.
- External validation, image size and Typst layout passes affect elapsed time. Each recorded partial selection requires a digest check during ownership validation. No word, scene or chapter count limit was added. The existing nesting guard and provider page limits still apply.

See [verification and tested scale](verification.md) for the automated coverage and full novel trial.

## Desktop memory

The editor keeps source buffers and text history across scene switches. Only the active editor needs a full semantic projection and Qt layout. An open preview can add a separate layout. After checking the file size against the configured limit, the reader requests that size plus one byte. Qt can retain capacity for the entire request, so requesting the limit for every scene wasted memory across a book. The extra byte detects growth and the reader still checks the length and file identity after reading. See the [GUI measurements and scale estimates](archive/gui/implementation/11-integration.md#memory-and-larger-books).

## Compiler startup on Linux

The GUI checks session ownership before accepting compiler results. Querying the child from the GUI after startup can fail if the process has already disappeared. Each job now has a private nonblocking eventfd with close-on-exec. In the [child setup callback](../gui/src/cli/processgroup.cpp), setsid creates the session and group and returns the leader PID. The child writes that result before exec. A failed setup reports the Linux error when possible and exits without launching the compiler. The GUI checks the recorded session against the PID reported by QProcess. Missing or mismatched confirmation fails the job. Cancellation still verifies ownership before signalling the group. The [client tests](../gui/tests/client.cpp) cover late confirmation after exit, forced session failure, absent confirmation and cancellation with descendants.

## Visual names in the project tree

The desktop stores visual names as top-level strings in `.rustaaja-gui/names.toml` keyed by project-relative paths. The filename is the fallback. Duplicate labels are valid. The compiler continues to identify items by the paths in `structure.toml`, and heading generation is independent of visual names.

The optional `[registrations]` table in the same GUI file remembers settings removed from the manifest by moves. A relative path identifies a saved part title, chapter title and numbering, or scene separator, plus the local enabled flag and sibling position. A folder may retain settings for an alternate role. Storing both labels and registration history in one file lets the existing revision check, atomic write and rollback cover both. GUI moves remap descendant keys and deletion discards them. External renames bypass that mapping.

Registration walks only the two legal levels below a part. It restores compatible settings and orders remembered children by saved position, then new children by numeric filename collation. A role conversion cannot discard registered children. Once restored, the manifest owns the active settings. The CLI has no dependency on GUI metadata.

When moving into another folder, the GUI reserves unused destination names before writing. It adds a numeric suffix to incoming names that conflict in the manuscript or **Other files** and retains the original label. Explicit filename edits still reject an occupied destination. The file plan uses exclusive renames. The GUI remaps descendant labels and open files according to the final paths. It writes the names file last and attempts to restore the manifest and physical paths on ordinary write failure. This does not provide crash recovery. External renames cannot carry labels automatically because the project has no stable item IDs.
