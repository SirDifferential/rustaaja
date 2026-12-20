# Task 06 — EPUB 3

Prerequisite 05. Read EPUB_EXPORT.md and STYLE_SYSTEM.md, TESTING.md, CLI contracts.

Confirm normative EPUB 3.3 and EPUBCheck version. Implement staged OCF ZIP, metadata, manifest/spine/nav, safe XHTML escaping, minimal stylesheet, semantic style classes and embedded scoped font faces, chapter splitting, fullpage/in-flow images, cover, generated front and back matter. No copy of Scrivener CSS. Implement build epub and artifact validation/publish path. Tests for mandatory nav even partial, no body font override, nested custom font with plain text after, linked TOC, cover, split paragraphs and resource manifest. Verify all examples with EPUBCheck; missing tool clear failure.

Deliver exporter/validation integration and relevant fixture evidence. Acceptance: valid EPUB, deterministic output with fixed inputs, no global fonts/fixed body sizing, no inline clutter, referenced assets only, preservation of text/order and prior good artifact on failure. Reader rendering limitations documented, no reader matrix.
