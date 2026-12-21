# Task 09 — Integration and hardening

**In progress.** Task 08 approved. The automated checks, synthetic review and [author-authorized novel trial](09a-example.md) with placeholder art passed. The author approved compact licensed images for the demo. See the [illustrated trial](09a-example.md#illustrated-edition) for the approved profile override and pending review. Schema and protocol remain at version 1.

## Combined publication

- The CLI parses the active manuscript once and resolves the same selection for each requested profile. The default order is EPUB, ODT, paperback PDF. A custom profile with `all` is an argument error. Selections retain global numbering and use separate names derived from the profile, target and ordered scene paths.
- A batch holds one exclusive, nonblocking Linux directory lock from staging through verification and publication. Each exporter gets its own private directory. The host captures tool data separately from the event stream, discards unused output and drains stderr while retaining up to 16 KiB per invocation through the shared runner.
- All selected artifacts must pass their validators, including strict warning handling, before the first publication. The compiler checks file identity and change time for opened sources, destinations, the prior ownership manifest and verified artifacts. It also checks that the build and staging directories still occupy their original locations.
- Same-filesystem renames install the ownership manifest first, then each artifact. If a later rename fails, the command fails and reports only the artifact paths already installed. An index entry can be reserved without a file. There is no multi-file rollback or crash-durability guarantee. The lock coordinates compiler processes. Independent writers can still race the final checks.
- NDJSON v1 reports ordered, matching phases, diagnostic counts, emitted paths and a terminal status. Exclusions count once as information. Strict warnings retain their severity. Tests cover normal success, validation, arguments, exporter and environment failures. Internal error code 5 is reserved for unexpected faults.

## Recovery

`novel clean` discovers the project from `book.toml`, leaves a missing build directory absent and uses the publication lock when the directory exists. It checks manifest structure, version, target, profile, selection fingerprint, filenames and all directory entries before deleting the first file. It refuses unrelated entries, symlinks, hard links and unexpected directories. It unlinks individual files and finally the manifest, reporting each successful removal. An interrupted clean can be retried if the manifest remains intact.

The manifest records ownership by path. Keep edited copies elsewhere. No lock file needs deletion. Wait for any other compiler process to exit before inspecting leftover staging. If a directory is stale or ownership is uncertain, preserve it outside the project in private storage. For a damaged manifest, preserve the entire build directory outside the project and rebuild in a fresh directory. Do not invent manifest entries or recursively delete an unfamiliar directory.

## Evidence

Linux x86-64, Rust and Cargo 1.85.0, GNU sha256sum 9.4, Zip 3.0, UnZip 6.00, EPUBCheck 5.2.1 with Java 21, libxml2 2.9.14 with local ODF 1.3 schemas, Writer 24.2.7.2 with python3-uno, Typst 0.15.1, qpdf 11.9.0 and Poppler 24.02.0. No new dependencies or downloads.

```sh
cargo fmt --all -- --check
cargo clippy --locked --offline --all-targets -- -D warnings
cargo build --locked --offline
cargo test --locked --offline
git diff --check
```

All passed, including 69 Rust tests. The [integration tests](../../tests/integration.rs) share the [synthetic print fixture](../../tests/support/print.rs) with the PDF tests. Real validators run on full and partial outputs. Failure injection covers Typst, noisy XML validator failure, an ownership index write failure, a strict postflight warning and a failed second rename. Earlier published bytes survived failures before publication. A separate lock and source-edit test checks rejection during a running build. Cleanup tests cover absent and empty directories, traversal, links, unrelated files, stale staging and repeated cleanup.

A local review copy in ignored `target/09-proof` uses the Task 08 Garamond variant, with the block character style registered for all profiles. The 241-word fixture includes deliberate page breaks to exercise the provider minimum. The following commands passed with PROJECT set to that copy.

```sh
target/debug/novel --project "$PROJECT" validate --all-export-profiles --strict
target/debug/novel --project "$PROJECT" stats
target/debug/novel --project "$PROJECT" build all --strict
target/debug/novel --project "$PROJECT" build all --chapters 3 --strict
target/debug/novel --project "$PROJECT" build odt --chapters 1-2 --strict
```

| Debug build | Elapsed | Maximum RSS in KiB | Result |
|---|---:|---:|---|
| All full | 3.18 s | 301148 | Three outputs, PDF 42 pages |
| All chapter 3 | 3.13 s | 298324 | Three separate outputs, PDF 24 pages |
| Critique ODT 1–2 | 0.36 s | 14532 | Interlude retained, front and back matter omitted |

Single Linux wait4 observations include child process high-water marks and do not measure simultaneous total memory. Tests were running concurrently. Repeating the full build in NDJSON mode produced 23 records, one exclusion, zero warnings and three artifact events after verification. SHA-256 comparisons matched for all seven outputs and the manifest, and both the review copy and public source files were unchanged. ZIP integrity and XML extraction confirmed the expected selection boundaries and Unicode blocks. Both PDFs passed qpdf checks. The full PDF matched the visually reviewed Task 08 Garamond proof byte for byte.

## Complexity review

The design targets 500k words, 50k words per chapter and 100 scenes per chapter. No corpus of that size was created or timed.

- The scanner traverses the manifest and filesystem with indexed registered paths and sorted directory entries. The lexer advances byte offsets and scalar columns in order. Paragraph processing and word counting work on local blocks. Registry and style lookups add map costs.
- Numeric selection maps chapter numbers to positions, sorts ranges and sweeps the inventory once. For N nodes and R ranges the expected cost is O(N + R log R). Exact paths use hash sets. Resolution visits each chapter's own scenes once per profile. Print coverage separately walks every active scene before selection.
- The parsed book, up to three resolved documents and selected assets consume memory proportional to input and generated data. Each resolved document is released after staging its target. EPUB splits at block boundaries. ZIP packaging buffers generated members. PDF planning and verification also retain JSON structures, page objects and extracted words. Tool data can dominate peak memory.
- External validation, image size and Typst layout passes affect elapsed time. Each recorded partial selection requires a digest check during ownership validation. No word, scene or chapter count limit was added. The existing nesting guard and provider page limits still apply.

## Novel acceptance pending

The author subsequently authorized a public example from the compiled manuscript. See [Task 09a](09a-example.md) for the 113,523-word integration run and [Task 09b](../../tasks/09b_EXAMPLE_REVIEW.md) for open asset and presentation decisions. Original inputs, intermediate materials and private media proofs remain excluded. Task 10 awaits acceptance or an explicit author-approved resolution.

## Host tool compatibility

The author approved minimum versions for all four publishing tool families, superseding the exact runtime pins in earlier milestone reports. Typst 0.15.1, qpdf 11.9.0, Poppler 24.02.0 and EPUBCheck 5.2.1 were the minimums and the releases used for the integration run. The same numeric comparison applies to the EPUBCheck report. Artifact validation and print limits remain unchanged.

Formatting, Clippy, offline build, all 71 tests and whitespace checks passed using the commands above. A temporary version wrapper reproduced the Debian qpdf 12.2.0 banner while delegating PDF operations to 11.9.0. The output matched the synthetic proof. An 11.8.9 banner and a malformed banner both produced E0602 and exit 4 with the previous PDF intact. Actual qpdf 12.2.0 execution remains untested here.
