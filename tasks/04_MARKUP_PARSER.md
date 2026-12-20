# Task 04 — Markup and semantic model

Prerequisite 03. Read MARKUP_LANGUAGE.md, DOCUMENT_MODEL.md, TESTING.md.

Implement lexer/parser and generic inline/block nodes, source spans, attribute/escape rules, whitespace modes and warnings, Unicode preservation, style registry structural checks, image/pagebreak constraints, parser errors and validation across active scenes plus dedication. Collect asset references and validate path/file format; do not parse excluded scenes. Preserve escape protection for Task 05. No exporter-specific markup. Add grammar fixtures including crossed tags, nesting/paragraph boundaries, malformed strings, CRLF/Unicode scalar positions, literal redaction glyph, unknown tag and custom user tag. Linear parse and indexed lines.

Acceptance: all grammar tests pass, validation reports every independent scene issue, strict warnings work, NDJSON spans correct, malformed active scene fails even if eventually unselected, no source changes or implicit repair. Deliver parser/model and diagnostic tests; no rendering.
