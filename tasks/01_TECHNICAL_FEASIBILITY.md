# Task 01 — Print and dependency feasibility

Prerequisite Task 00 approved. Read PDF_EXPORT.md, STYLE_SYSTEM.md, DESIGN.md. No application implementation yet.

1. Verify current official KDP requirements for chosen products/trim/bleed/margins/boxes/font embedding/image quality/page counts/file formats. Record exact URLs/date, values and qualifications. Use Task 00 DOCX candidate defaults, not reference CSS; discuss mismatches.
2. Build small isolated proof of concept using Typst, then LuaLaTeX if needed. Exercise physical geometry, recto/verso asymmetric bleed, cover-fit illustration, part title page, named chapter, parity blank, headers/footers suppression, page labels & TOC, nested styles, embedded custom font and Unicode (including block glyphs), small caps/hyphenation. Measure PDF boxes/labels/embedded fonts and inspect pages. No massive manuscript generation.
3. Identify version-pinned tools for PDF preflight, EPUBCheck and ODT XML/office checks, required Linux dependencies and distribution implications. Evaluate Rust libraries only as necessary to inform decisions, not scaffold app.
4. Record limitations and how to satisfy KDP, whether postprocessing with existing trusted tools is needed, and deterministic output caveats. If neither engine works stop and ask.

Deliverable docs/implementation/01-feasibility.md including commands/tool versions, small fixture/output evidence (no private files), capabilities table, documented approved engine/preflight choice and author-approved default print settings. Acceptance: demonstrated geometry, labels/TOC/embedded fonts and verified constraints; unresolved blockers explicitly accepted by author or gate not complete. Update PDF contract/profile with approved defaults. Never claim actual provider acceptance based solely on a successful compile.
