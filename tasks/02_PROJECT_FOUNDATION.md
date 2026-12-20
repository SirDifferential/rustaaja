# Task 02 — Rust foundation

Prerequisites Tasks 00 and 01 accepted. Read DESIGN.md, CLI_SPECIFICATION.md, NDJSON_PROTOCOL.md, TESTING.md.

Create minimal Cargo workspace, CLI novel, modules/core boundaries and typed error/source span system. Choose justified maintained dependency crate versions, commit Cargo.lock and document MSRV/toolchain/Linux setup. Implement CLI argument parsing and NDJSON/human sink/exit status foundation (unsupported commands clearly fail until implemented), no external tool output on stdout. Establish small fixture and tests, formatting/lint/test commands. Define path/process adapter and safe build staging approach without speculative abstractions. Add repository ignore rules for generated/private content; never put the real novel in repo.

Deliver code foundation, dependency decision report, tests for CLI args/NDJSON diagnostics and error exits. Acceptance: cargo fmt/clippy/test pass, no Git dependency at runtime, no premature parser/exporter/GUI code, version 1 only. Record limitations for commands not yet assigned.
