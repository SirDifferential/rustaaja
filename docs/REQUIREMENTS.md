# Requirements and acceptance matrix

MUST denotes release requirement unless explicitly gated or deferred. SHOULD denotes a preferred design that can be changed with documented approval.

| ID | Requirement | Acceptance evidence |
|---|---|---|
| R01 | Plain UTF-8 per scene, no rich-text data or editor dependency | Parse sample in any text editor; unchanged source hashes |
| R02 | Mandatory parts > chapters > scenes, manifest order only, suppress lone part heading | Reorder names in TOML without filename changes; tree and output agree |
| R03 | Named unnumbered chapters anywhere, numbered+named override, global numbering | Example numbered sequence 1, Interlude, 2, 3 with decimal and English word labels. Introductory part uses a named unnumbered chapter |
| R04 | Out-of-build files permitted and listed; missing registered nodes error | Excluded invalid markup is not parsed; broken active ref fails |
| R05 | Generic semantic inline/block tags, nesting, custom definitions and strict errors | Add arbitrary tag by config alone; malformed examples rejected |
| R06 | Whitespace normalization, preserve-lines blocks, escaping, Unicode | Grammar fixture suite; redaction glyphs unchanged |
| R07 | Export profiles independent of semantics; typed scoped styles, font resources | Same text with different emphasis appearances; no leaked font |
| R08 | Valid reflowable EPUB 3; reader controls normal font; navigation and optional supplied cover | EPUBCheck, package/link/CSS assertions |
| R09 | Editable ODT for critique/editing; named reusable styles; images | XML/package checks and LibreOffice edit/open smoke test |
| R10 | Print-ready PDF using existing engine; KDP initial production target | Approved feasibility report, physical boxes and typography checks |
| R11 | Full-page and in-flow images; format-appropriate scaling/crop; alt attributes | Image placement and aspect ratio checks |
| R12 | Auto TOC: parts, chapters, back matter only; EPUB links and print page labels | Targets resolve; printed labels match pages |
| R13 | Generated front matter configurable; ISBN optional EPUB, mandatory print | Profile checks and generated pages, dedication file |
| R14 | Scene separators rule/space/image; per-scene override; chapter break without accidental blank pages | No final separator; boundaries and image-only scene fixtures |
| R15 | Partial part/chapter/scene export preserves original numbering; contiguous range includes interludes; no part headings/front/back/visible TOC | Selection fixtures; EPUB nav remains valid |
| R16 | Always validate every active manuscript scene even on partial builds | Invalid unselected active scene fails; excluded scene does not |
| R17 | Linux CLI init/validate/tree/stats/build/clean, NDJSON and stable exit status | Command and protocol tests |
| R18 | Git-friendly files, no Git dependency or commands; full builds only | Build in non-Git directory; excluded build output |
| R19 | Source safety, path confinement, staging and deterministic outputs | Fault injection, traversal tests and repeat builds |
| R20 | Architect for 500k words, 50k/chapter, 100 scenes/chapter; no artificial caps | Algorithmic review and external 120k novel integration |
| R21 | Book-level language; opt-in punctuation/hyphenation; no dialogue proofreading | Text transformations and escapes; no inferred repairs |
| R22 | Version 1 during development; future GUI only through CLI, raw file edits | Contract inspection and NDJSON tests |
| R23 | Reference discovery before coding, no Scrivener compatibility | Author-approved Task 00 findings |
| R24 | No proprietary manuscript committed | Repository and artifact review |

Non-goals: GUI, round-trip edits/import, cross-references, author-authored hyperlinks, foot/endnotes, drop caps, double-page spreads, print cover design, database, plugins, sync, Git commands, cache, migration before first release, accessibility certification and reader compatibility matrix. Generate required semantic headings, image attributes and reading order nonetheless. Full print layout is authoritative; ODT pagination and EPUB reader choices are not guaranteed.
