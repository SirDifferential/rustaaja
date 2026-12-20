# Task 00 — Blocking reference manuscript investigation

**Prerequisites:** none. Read AGENTS.md, README.md, docs/REQUIREMENTS.md, PROJECT_FORMAT.md, MARKUP_LANGUAGE.md, STYLE_SYSTEM.md and exporter contracts.

**First action:** ask the author to supply the private sample Scrivener project (including its DOCX export settings and referenced assets where available) AND the existing EPUB 3 export. Explain why; stop awaiting both references. Do not write application implementation, scaffold Rust, or move to Task 01 until both have been investigated and the author has approved your findings and any amendments. If either is unavailable, obtain explicit author decision before changing the gate. Do not request existing print PDF or ODT as prerequisites.

## Work

- Confirm permission and location of private inputs outside repo; read-only. Inspect archive safely (no traversal, no executing document content). Never upload elsewhere or commit private data, personal paths, extracted content, screenshots or logs.
- Review hierarchy, ordering, named/numbered sections, scene breaks, plain manuscript text, Unicode, custom formatting intentions, fonts/assets, image placement, front/back matter and actual navigation/cover in existing EPUB. Inspect Scrivener DOCX export configuration for candidate print defaults (page dimensions, margins, typography etc. actually present). Do not treat generated per-scene page styles, RTF, CSS or incidental LibreOffice formatting as requirements.
- Compare every observed intentional feature to R01–R24 and contracts. Flag ambiguities and missing features; propose minimal solutions and ask author. Reference EPUB for intended content/presentation, not generated markup/CSS architecture.
- Do not implement compatibility/import. If author agrees, one-time private extraction/copy of content sans Scrivener formatting can later create external fixture; keep it outside source repo. No need to extract whole manuscript now.
- Existing PDF/ODT optional later only for author-led visual comparison, not inputs here.

## Deliverables and acceptance

Non-private findings report docs/implementation/00-findings.md (no manuscript excerpts) listing inspected artifacts by type, feature coverage/gaps, style/assets requirements, candidate print default values with provenance, unresolved questions, proposed spec amendments, explicit non-goals and plan for external test project. Separate any confidential notes outside repo. Author approves findings, resolves questions and approves changes; record approval in report. Update relevant contracts and example only with approval. Stop after report and request approval; do not code. Gate cannot be marked complete simply because files were acquired.
