# Architecture

The software is a compiler, not a document editor. Content, structure and presentation are independently versioned plain files. The semantic IR must not contain HTML, ODT XML or typesetter source as its canonical representation.

## Pipeline

1. Resolve project root, parse TOML strictly, validate path tree and asset references.
2. Parse every active scene independently with source spans; collect diagnostics and used tags/assets. Dedication is parsed if present.
3. Build complete semantic book, assign section numbers globally; no export-specific structure in parser.
4. Validate requested export profile(s), apply selection to complete book, plan headings, separators and front matter. Resolve typed styles, apply opted-in punctuation to text only.
5. Export through independent backend adapters, staging outputs on same filesystem as build destination.
6. Run format validation; publish successful artifacts atomically, report outcome via CLI.

One in-memory book is appropriate. Parsing, source-span indexing, selection and traversal should have time proportional to input size plus output; index tags, paths, assets and section numbers with maps. Avoid quadratic string concatenation or scanning all scenes per chapter; stream binary assets into archives where practical. Do not add concurrency/cache or huge fixtures. EPUB split at safe block boundaries independently of chapter boundaries.

## Rust layout

A Cargo workspace with a small CLI binary named novel and library modules (or crates where meaningful): project (schema/filesystem), markup (lexer/parser), model (semantic IR), compiler (selection, styles, typography), diagnostics, exporters (epub, odt, pdf) and platform/process adapter. Prefer cohesive modules over empty crates, and inject filesystem/process interfaces only where needed for tests. The core library must not depend on CLI or exporter internals. Exporters consume immutable resolved document and asset resolver; no direct traversal of manuscript.

Use typed Rust data, maintained TOML/serialization, Unicode, CLI, XML and ZIP libraries. Pin Rust dependencies in the lockfile. Enforce minimum publishing tool versions and record the versions tested. No shell for invoking tooling: argv, bounded subprocess logs, explicit working directory, no network fetches at build time. PDF backend selected after proof of concept; EPUBCheck is required for validated EPUB builds; ODT checks and PDF preflight tools chosen and documented. Missing executable/version must produce explicit dependency failure.

## Invariants

- Read-only input operations; output only under project's build directory. No source changes from typography, error repair or migration. init is sole source-creating CLI action.
- Reproducibility: stable manifest order, stable path-derived identifiers, fixed or explicit build timestamp, deterministic ZIP entry order/timestamps, consistent tool versions for byte comparisons; disclose unavoidable backend variance.
- Build staging is scoped to project-owned build directory; reject symlink escapes, traversal and output targets outside it. Serialize builds/clean with exclusive lock; fail clearly if busy. Stage validated artifacts then atomic rename each, never truncate existing outputs. For build all, validate/stage every target before publishing any; per-file atomic release, report rare filesystem failures and exact committed paths (no claim of multi-file atomicity).
- Inputs should remain stable through a build; detect changes to read files before publication (hash or equivalent). No filesystem watchers initially.
- Author licenses fonts manually; no certification or mandatory checkbox. Missing font/glyph support must be diagnosed where detectable. No automatic arbitrary font substitution.
- Linux first; future platform adapters for path/process handling. Future GUI directly edits project files (atomic writes) and uses NDJSON CLI; no library ABI required.

## Decision status

Confirmed: Rust, TOML, custom BBCode, external Git, no GUI/import, explicit manifest order, export profiles, full builds, separate back matter. Tasks 00 and 01 were approved. See [print decisions](implementation/01-feasibility.md). Writer index refresh and EPUB splitting passed integration tests. The author approved deferring automatic quotes and apostrophes in [Task 05](implementation/05-compilation.md).

## Engineering defaults

The detailed contracts specify flags, codes, field names and units, path-based identities that change on rename, supported assets, path restrictions, profile names, deterministic output names and build locking. Other proposed defaults include the 250 kB soft EPUB split threshold, named chapter override, full-only back matter, optional early publication fields, ISBN-13 checksum validation, starter tags, typed properties and independent transformation switches. These remain reviewable unless explicitly approved. Seek approval before changing public contracts.

## Chapter openings

Render the chapter heading once and target it from the TOC. When the first selected content is full-page art, place the heading on its own page or EPUB document, then each illustration on a dedicated page or document in manuscript order. Prose follows without repeating the heading. The same rule covers chapters consisting entirely of full-page illustrations. In-flow images retain their ordinary placement.
