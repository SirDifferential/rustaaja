# Task 02 — Rust foundation

**Approved by the author.** Task 01 accepted. A single Cargo workspace package owns a library for shared diagnostics and a binary for parsing, routing and output. No project loading, markup parsing or exporting in this milestone. All six commands must fail clearly until their handlers are implemented. Help and version are human-readable. Recognized argument errors use E0401 and exit 2. A write failure goes to stderr where possible and exits 4. A broken output channel may lack a terminal record.

## Dependencies and setup

Linux x86-64, GNU linker and libc. Rust 2024 edition, tested minimum Rust 1.85.0. The dependency constraints request clap 4.5 or compatible for typed arguments, help and conflict checking, serde 1 for structured diagnostics and serde_json 1 for escaped JSON records. Use standard library process tests against Cargo's built executable. Defer TOML, Unicode, ZIP, XML and backend dependencies until their first use. Neither Git nor document tools are runtime requirements for the foundation.

The rebuilt sandbox supplies the registry cache. Keep Cargo.lock with the sources. The offline resolution locked 28 packages including clap 4.6.10, serde 1.0.230 and serde_json 1.0.157. No Git checkout exists at the workspace root, so the lockfile was generated but could not be committed.

## Platform boundary

- Project discovery will start at the supplied directory or current directory and search ancestors for book.toml except on init. The path adapter will retain OS paths for filesystem calls and expose validated UTF-8 project-relative paths for diagnostics. Check each component without following symlinks, reject traversal and aliases. For mutation use directory-relative no-follow operations to avoid check/use races.
- Use std::process::Command with explicit executable, argv and working directory. Never execute manuscript or profile strings. Close stdin, pipe stdout and stderr separately, drain both concurrently into bounded diagnostic buffers, and never inherit the CLI stdout. Map missing tools to E0602 / 4 and backend failures to E0501 / 3. No subprocesses required now.
- Build and clean will hold the same exclusive project lock. Validate build ownership and paths, create a private unique staging directory within build, write only there, verify all targets and recheck source hashes before publishing. Replace each file by same-filesystem rename and record actual committed paths in the ownership manifest. Disclose partial publication on rename failure. Remove only verified owned paths. No cleanup or staging implementation in Task 02.

## Verification after rebuild — 2026-12-20

Rust and Cargo 1.85.0, rustfmt 1.8.0-stable and Clippy 0.1.85 are available under /opt/rust/bin on x86_64-unknown-linux-gnu. The writable registry cache worked without downloads.

- Passed `cargo generate-lockfile --offline` and `cargo build --offline --locked`.
- Applied `cargo fmt --all` and passed `cargo fmt --all -- --check`.
- Passed `cargo clippy --locked --offline --all-targets -- -D warnings`.
- Passed `cargo test --locked --offline` with two unit tests and five integration tests.
- With PATH set to /nonexistent, the binary reported novel 0.1.0. The NDJSON build invocation with reversed chapter range 3-2 emitted E0401, three ordered records and matching terminal and process status 2.
- No book artifacts were produced, so artifact validators do not apply. The author approved both protocol decisions below.

## Approved protocol decisions

Schema version remains 1. Every NDJSON event has a command key. Only missing or unknown commands use null, with E0401 and exit 2. A later token matching a command cannot replace an unknown command. Invalid arguments to a known command preserve its name. All six valid but unimplemented commands report E0902 and exit 4 in human and NDJSON modes. E0602 remains reserved for missing dependencies.

After the container rebuild, the offline cache worked. After applying these decisions, all checks above passed again. A separate smoke test ran all six commands with PATH set to /nonexistent and the example as project. Each returned E0902 on stderr with exit 4, empty stdout and unchanged example paths and file hashes. The author approved Task 02 and authorized Task 03.
