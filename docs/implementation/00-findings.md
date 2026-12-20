# Task 00 — Reference review

**Author decisions recorded below.** Approved amendments applied to the specification and synthetic fixture. No implementation. The author supplied a separate private folder alongside the specification in the shared workspace. There is no Git checkout here. Keep the entire private folder outside any future checkout and release archive.

## Author decisions

The author approved the following choices in response to the initial report. These supersede the earlier proposals below.

1. Optional English chapter numbers. The profile uses headings.chapter_number_format with decimal as default and english-words as the opt-in. Command-line selection stays numeric.
2. Model introductory prose as an ordinary custom-titled part. The example uses one named unnumbered chapter under it, preserving the existing hierarchy. No new front matter field.
3. Both end groups are flat named backmatter chapters with ordered scenes, excluded from partial selections. No child navigation.
4. Target the single heading before dedicated opening art, including art-only chapters. Prose follows without another heading.
5. Keep URLs as visible text only.
6. Literal stars are unnecessary. Retain the existing rule, space, image and per-scene suppression options.
7. Asset observations stand. No private extraction authorized by these decisions.
8. Trial EB Garamond 11 pt with 1.2em leading and 1em indent, next-page chapters, recto parts and Roman front numbering. Geometry and running heads remain feasibility candidates.

The author explicitly excludes importers, rich-text reconstruction, CSS replication, editor emulation and per-scene page styles.

## Initial evidence and proposals

1. **Structure and numbering** (R01–04, R12, R20). The draft contains two front folders (one empty, one with a text child), two narrative parts with 10 and 12 chapters and 30 and 23 scene documents respectively, then two named groups. All 60 draft text children have local content files and are included. Keep explicit manifest order and continuous numbering. The EPUB spells out English part and chapter numbers through twenty-two. Part titles already allow this. Recommend an optional English number-word setting for chapter labels in STYLE_SYSTEM and DOCUMENT_MODEL, retaining decimal by default and numeric CLI selection. Alternatively approve decimal headings throughout. No evidence requires changing named chapter rules.
2. **Front matter** (R08, R12–13). The EPUB 3.0 spine starts with navigation, dedication and a substantial separate prose item before part one. No separate title or copyright document. The package marks a JPEG cover but has no cover spine page. Keep supplied cover display per EPUB_EXPORT and use existing switches for generated pages. Confirm whether the prose should remain before part one with its own TOC entry. If so, add one optional titled introductory scene after dedication, outside numbering and partial builds, in PROJECT_FORMAT, DOCUMENT_MODEL and exporters. Otherwise identify its intended placement. Recommend retaining the normal visible TOC order and excluding dedication from navigation.
3. **End matter** (R02–03, R11–12, R15). The TOC has six top-level entries. After the two parts it groups three items under one heading and two under an appendix heading. The latter includes a sequence of seven portrait images. Confirm whether the first group belongs in partial narrative selections. Recommend treating both as back matter with named chapters containing ordered scenes and a heading for each group. This removes child navigation. If child links matter, extend the flat backmatter model with one optional grouping level and update all TOCs. Confirm whether each image needs its own uncropped print page. For complete pages use text-area fit with explicit breaks, or add a PDF fit option if dedicated borderless pages must preserve every edge. Current fullpage PDF crops.
4. **Opening art** (R08–12, R14). The first and third chapter headings precede images, then epigraphs and prose. Chapter six has two successive images after the heading. Other art occurs at chapter ends. A spine split alone cannot establish page intent. Recommend heading first with TOC targeting the heading, then opening art, then prose, with no repeated heading. This changes DESIGN, DOCUMENT_MODEL and exporter ordering. Confirm whether to retain the proposed art-first policy instead, and whether the opening art should occupy dedicated pages. Keep the proposed heading-only opener for wholly illustrated chapters unless directed otherwise.
5. **Links** (R05, R08–10). Six end-matter links display their full destinations. Recommend preserving visible URLs as literal text in all targets. Clickability would require an explicit change to the hyperlink non-goal and markup, validation and exporter contracts. No links were followed.
6. **Styles and breaks** (R05–07, R14, R21). Keep scoped epigraph and attribution blocks, emphasis, strong and optional preserve-lines verse. Confirm any special font, alignment or attribution requirements. The EPUB has 133 epigraph-class paragraphs and 101 spans with the same class. Review their intended boundaries manually before transcription. Curly quotes, apostrophes, dashes, ellipses, bullets and accented letters occur. Preserve Unicode with substitutions off. Retain the block-glyph fixture even though that glyph was not seen in spine text. The EPUB has 26 underscore separators and 22 empty separator paragraphs. The DOCX scene layout specifies spaced asterisks. Recommend a centered graphical rule for visible breaks and explicit space or none for quiet transitions and art. Confirm if literal stars are essential. Empty paragraphs, duplicate empty headings, generated classes, scene-level navigation and file splits are unreliable evidence of intent.
7. **Assets** (R07–11). The EPUB contains 42 spine documents, 13 interior image placements with nonempty alt attributes, six interior JPEG resources, seven PNG resources and no packaged fonts. Review alt descriptions for meaning. Six illustrations range from 792 to 1000 pixels wide, the seven appendix images are 2207 × 3330. Only two standalone raster files were found in the project, one matching cover dimensions. Embedded or linked originals were not verified. Obtain original art and licensed font faces before production testing. Do not infer print suitability from EPUB resolution.

## Candidate print settings for decision 8

The active output was EPUB. The saved last-used DOCX identifier resolves to a project compile format with Scene mapped to Section Text. Values below come from that format's XML.

| Evidence | Recommendation pending approval |
|---|---|
| Portrait paper 441.36 × 666 points at unit scale | 6.13 × 9.25 inches physical page. Verify trim and bleed separately in Task 01. |
| Left 0.76, right 0.40, top and bottom 0.49 inches | Trial inner 0.76 and outer 0.40 inches, vertical margins unchanged. Mirroring is an assumption. |
| Alternating centered headers, author on recto and project title on standard pages, centered page numbers, omit on blanks | Enable running heads with book title on verso and centered folios. Confirm suppression on section openings where a separate empty header is configured. |
| Header and footer EB Garamond 9 pt, separator override EB Garamond 12 pt | Trial these sizes. Add typed header/footer size and alignment controls only if required. The separator size provides no body-size evidence. |

Body face, size, leading and indent are unresolved without interpreting rich-text formatting. Recommend testing EB Garamond 11 pt, 1.2em leading and 1em indent as new trial choices with author-supplied faces. Keep chapter starts on next page, parts recto and Roman front numbering provisionally. No provider compliance, bleed or pagination conclusion follows from this review.

## Scope and verification

R15–19 and R22–24 retain full validation before selection, read-only sources, staged publication, CLI-only operation and schema 1. These workflow requirements cannot be tested from exports. No importer, RTF reconstruction, generated CSS replication, editor emulation or per-scene page styles. No private content copied to this report.

Read-only checks passed using find and python3 - with Python 3.12.3, ElementTree, zipfile and Pillow 13.0.0. Checked symlinks, archive names, duplicate entries, expanded size and CRC, parsed binder and compile XML, container, OPF, navigation and all spine XHTML, counted structural elements and inspected raster dimensions in memory. No extraction, document execution or external requests. Review covers exported text and project structure. No word-for-word source comparison or visual rendering. Formatting, lint, application tests and artifact validators skipped because this is a reference review with no compiler or generated outputs. CRC and XML checks do not establish EPUB conformance.

After separate author agreement, prepare a private integration project outside the repository by copying plain content once, manually mapping meaningful styles and assets, checking order, omissions, Unicode and image boundaries against the references, then testing full and partial exports at the integration milestone. Keep manuscript, logs and outputs private. Use only small original public fixtures.

## Amendment checks and remaining review

Python 3.12.3 with tomllib and pathlib checked all six example TOML files, registered scenes, the introductory part, numbering, profile settings, opening image and local Markdown links. A text search checked for obsolete art-first instructions. No application exists to run exporter tests.

Individual approvals are recorded above. The author explicitly approved Task 00 and authorized Task 01 on 2026-12-20. Recommend retaining existing image options for appendix pages (in-flow fit with explicit breaks where cropping would lose information) and evaluating running heads and geometry during feasibility. No extra PDF controls proposed at this stage.
