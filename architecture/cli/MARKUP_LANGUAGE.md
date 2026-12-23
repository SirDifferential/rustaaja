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
- Block tags and directives must occupy their own logical line (allow surrounding horizontal whitespace), with boundary at each side; adjacent content becomes separate paragraphs. Multiline directive recognized as one token; only whitespace on same first/last line outside it. Block nesting allowed at paragraph boundaries. Inline tags may nest inline tags, but not cross blank line, block or scene boundaries. Crossed tags, empty styled blocks, empty inline pairs such as `[emphasis][/emphasis]` and unclosed styles remain errors. No automatic tag closure/recovery that emits content.
- An inline style containing only Unicode whitespace raises `W0202` at its opening tag. This includes spaces, tabs, nonbreaking spaces and single line breaks. The check uses decoded text before whitespace collapse. Nested styles count toward their parents, so `[emphasis][strong] [/strong][/emphasis]` warns twice. A letter, punctuation, escaped literal or combining mark makes its enclosing styles nonempty and meaningful.
- To clear the warning in `one[emphasis] [/emphasis]two`, remove the tags and keep the space between the words. Normal spacing rules still apply. If trimming removes all content, the compiler omits the empty run and any resulting empty paragraph.
- In preserve-lines block, single newlines become hard line breaks, no W0201; multiple newlines still separate paragraphs, multiple ordinary spaces collapse. Nested block's explicit/default whitespace mode governs its content. Hard line breaks are not legal in ordinary collapse blocks. Inline tags in preserve-lines may span a hard line break but not a paragraph.
- Structural directives may occur at scene/block boundaries, but `pagebreak`, `fullpage` and `fullpage-fit` require a top-level position outside any style. Images are block items at their manuscript position, not inline text glyphs. No hanging caption or text outside a directive.
- A scene ends independently; never carries open styles to next scene. Empty scene warning.

## Image directive

```text
[image src="assets/images/city.png" layout="fullpage" alt="Night city" crop="top" /]
[image src="assets/images/city-map.png" layout="fullpage-fit" alt="City districts" width="90%" /]
[image src="assets/images/map.png" alt="Northern map" width="80%" caption="The North" /]
[pagebreak /]
```

Every image requires a project-relative `src` under `assets/images` and an `alt` string. Use `alt=""` for decorative images. All layouts preserve the aspect ratio.

| Layout | Placement | Optional attributes |
| --- | --- | --- |
| `inline` (default) | In-flow block | `width`, plain-text `caption` |
| `fullpage` | Own page. PDF fills the sheet including bleed and crops the excess. | `crop` for PDF only, one of `center` (default), `top`, `bottom`, `left`, `right` |
| `fullpage-fit` | Own page. PDF and ODT center the whole image horizontally and vertically inside the margins. | `width` |

`width` accepts 1–100% of the text area and defaults to 100%. A fitted image scales down further if its height would exceed the available space. EPUB puts each full-page image in its own document and shows the complete image. Set `separator_after = "none"` between consecutive image-only scenes. A space merges with the page break. A rule or image divider between plates involving a fitted image triggers `E0302`.

`pagebreak` accepts no attributes. It requests a break in EPUB and starts a page in ODT and PDF. Redundant boundaries collapse. Unknown attributes and external URLs are invalid.

## Transformations and spans

The optional `em_dashes` and `ellipses` settings replace `--` and `...` with — and … in text. Escapes protect literal punctuation. For example, `\--help` renders as `--help`. Transformations leave directive attributes, surrounding spaces and existing Unicode punctuation unchanged. Write curly quotes and apostrophes directly. Enabling automatic quotes or apostrophes produces `E0306`.

Diagnostics use half-open UTF-8 byte ranges and one-based line and Unicode scalar column numbers. CRLF counts as one newline. Up to 256 styles may be nested at once.
