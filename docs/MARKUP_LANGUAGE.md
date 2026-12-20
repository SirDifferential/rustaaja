# Scene markup language v1

A strict BBCode-like grammar with registry-based structural typing. No HTML, Markdown interpretation, arbitrary scripting, font-name tags or implicit repairs.

## Lexical grammar (EBNF)

```ebnf
name        = lower , { lower | digit | "_" | "-" } ;
lower       = "a" ... "z" ;
digit       = "0" ... "9" ;
open        = "[" , name , "]" ;
close       = "[/" , name , "]" ;
directive   = "[" , directive_name , { ws1 , attribute }, [ws1], "/]" ;
directive_name = "image" | "pagebreak" ;
attribute   = name , "=" , quoted ;
quoted      = '"' , { attr_char | attr_escape } , '"' ;
attr_escape = BSLASH , (DQUOTE | BSLASH) ;
escape      = BSLASH , ("[" | "]" | BSLASH | DQUOTE | SQUOTE | "--" | "...") ;
ws1         = (" " | TAB | NL), { " " | TAB | NL } ;
BSLASH      = U+005C ;
DQUOTE      = U+0022 ;
SQUOTE      = U+0027 ;
```

attr_char = any Unicode scalar except double quote, backslash, control character/newline. Text char = any permitted scalar except unescaped brackets and backslash. Recognize escape tokens longest-first; unsupported escapes are errors. Name case-sensitive ASCII; reserve image and pagebreak. Unknown/mismatched/duplicate attributes or unknown directives error. No self-closing semantic tags or attrs on style tags. All literal brackets and backslashes must be escaped. Scene input strict UTF-8, no BOM (diagnostic error), reject NUL and non-printing C0 controls except tab and line terminators; do not normalize Unicode. Accept LF and CRLF, reject lone CR. Track original bytes.

## Structural grammar (after lexing)

```text
scene       := block_item*
block_item  := paragraph | styled_block | image | pagebreak
paragraph   := inline_item+
inline_item := text | escaped_text | styled_inline | hard_line_break
styled_inline := OPEN(inline_name) inline_item+ CLOSE(same_name)
styled_block  := OPEN(block_name) block_item+ CLOSE(same_name)
```

Semantic constraints:
- Blank lines (including whitespace-only lines) separate paragraphs. Leading/trailing ordinary ASCII spaces/tabs trimmed; repeated spaces/tabs and single newlines collapse to one space in ordinary text. Single newline inside ordinary paragraph warns W0201; not between paragraphs, at EOF, or at structural delimiters. Three+ newlines equivalent to one paragraph boundary. Preserve NBSP, narrow NBSP, other meaningful Unicode scalars. Across inline tags, whitespace is processed in logical text order, with spans retained; do not lose spaces around tags.
- Block tags and directives must occupy their own logical line (allow surrounding horizontal whitespace), with boundary at each side; adjacent content becomes separate paragraphs. Multiline directive recognized as one token; only whitespace on same first/last line outside it. Block nesting allowed at paragraph boundaries. Inline tags may nest inline tags, but not cross blank line, block or scene boundaries. Crossed close, empty styled nodes and unclosed styles error. No automatic tag closure/recovery that emits content.
- In preserve-lines block, single newlines become hard line breaks, no W0201; multiple newlines still separate paragraphs, multiple ordinary spaces collapse. Nested block's explicit/default whitespace mode governs its content. Hard line breaks are not legal in ordinary collapse blocks. Inline tags in preserve-lines may span a hard line break but not a paragraph.
- Structural directives may occur at scene/block boundaries, but pagebreak/fullpage must be top-level scene items (no enclosing style). Images are block items at their manuscript position, not inline text glyphs. No hanging caption or text outside a directive.
- A scene ends independently; never carries open styles to next scene. Empty scene warning.

## Image directive

```text
[image src="assets/images/city.png" layout="fullpage" alt="Night city" crop="top" /]
[image src="assets/images/map.png" alt="Northern map" width="80%" caption="The North" /]
[pagebreak /]
```

Attributes: src required, path under assets/images; alt required string (empty for decorative image); layout optional "inline" (default, in-flow block) or "fullpage"; width optional 1–100% (default 100%) only inline, percentage of text area; caption optional plain string only inline; crop optional only fullpage "center" (default), top, bottom, left, right. No stretch. Crop applies print only. Pagebreak has zero attributes, a best-effort explicit break in EPUB, page break in ODT/PDF; collapse redundant boundaries. No arbitrary attrs/URLs.

## Transformations and spans

Escaped text retains a protected flag/run until typography ends; escaping is not rendered. Do not transform attributes. Opt-in em dash replaces -- with U+2014, ellipsis replaces ... with U+2026; no spacing changes. Non-overlapping longest tokens, no mutation of existing Unicode punctuation. Smart quotes/apostrophes independent optional feature gated by Task 05 investigation; preserve already-curly quotes, support multi-paragraph open quotes and nested styles, do not infer missing closes or repair grammar. If unsupported in first release, reject enabled option with explicit diagnostic, never silently approximate. Configurable language-derived quotation pairs; author can write curly Unicode directly.
Example: \"example\" yields straight quotes; \--help remains --help. Protected runs break transformation matches. Text provenance uses half-open original UTF-8 byte ranges, 1-based line and Unicode scalar column; CRLF counts one newline. Lexer/parser should be linear; use explicit bounded/resource-safe nesting or stack (no arbitrary manuscript word caps). Diagnose malformed input with span and context, accumulate independent scene errors rather than abort whole discovery.
