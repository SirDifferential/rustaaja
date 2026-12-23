# Print and page layout decisions

## Engine and paper

Typst handles line breaking, hyphenation, mirrored pages and pagination. A fixed [template](../cli/src/pdf/interior.typ) receives the resolved document as JSON so manuscript text cannot become typesetter code. The exporter disables system and bundled fonts to make missing glyphs visible during validation. qpdf removes document metadata, including Creator and XMP, and inspects PDF objects. Poppler checks embedded fonts, images, text positions and page labels.

The starter targets a black-on-white paperback. We chose the listed 6.14 × 9.21 inch trim over a similar custom size because it has published page limits. Our implementation uses these values from the original [print options](https://kdp.amazon.com/en_US/help/topic/G201834180), [submission guidelines](https://kdp.amazon.com/en_US/help/topic/G201857950) and [margin guidance](https://kdp.amazon.com/en_US/help/topic/GVBQ3CMEQW3W2VL6). Check the provider’s current requirements before printing.

- The standard profile allows 24–828 pages. The check rounds odd counts up and includes intentional blanks. Resetting Arabic numbering on a recto keeps page parity consistent.
- Bleed adds 0.125 inch at the top, bottom and outside. All margins start at trim. An inner margin of 0.76 inch accommodates up to 700 pages. The vertical margins leave room for 9 pt running text.
- The [image check](cli/PDF_EXPORT.md#image-resolution) uses the effective resolution after scaling and cropping. The example’s reduced threshold allows a compact demonstration. A larger source image is required for production.
- The result is a single-page PDF 1.7 interior with embedded font subsets. The provider has not reviewed the output. The checks do not certify PDF/X, CMYK, cover fit or physical print quality.

| Final pages | Minimum inner margin (inches) |
|---|---|
| 24–150 | 0.375 |
| 151–300 | 0.50 |
| 301–500 | 0.625 |
| 501–700 | 0.75 |
| 701–828 | 0.875 |

## Maps and other illustrations

Maps can lose labels at the edges when cropped. Authors choose [image placement](cli/MARKUP_LANGUAGE.md#image-directive) per illustration so the same chapter can include a full-bleed painting and a map with margins. The fitted layout uses the profile’s text area to keep labels clear of the binding. PDF checks resolution at the resulting image size and verifies placement against physical page parity, including when page numbering restarts.

## Page openings

We measured the most common layout across 22 numbered chapters in a hand-corrected print reference. Twenty-one shared the same heading position and 19 shared the same starting position for prose. The illustrated example uses the same spacing for regular prose and epigraphs. Three chapters begin with dedicated plates after a heading-only page.

The table gives the top of Poppler text bounds in points below the page edge, excluding PDF bleed. These are measurements with EB Garamond. Other fonts and editors can change the bounds.

| Element | Reference | PDF | Writer |
| --- | ---: | ---: | ---: |
| Half-title | 178.4 | 178.7 | 178.4 |
| Title | 34.4 | 34.7 | 34.4 |
| Author | 512.6 | 512.8 | 512.8 |
| Copyright start | 365.6 | 365.9 | 365.6 |
| Dedication heading | 224.2 | 224.0 | 224.0 |
| Dedication text | 273.1 | 272.9 | 272.9 |
| Contents heading | 40.8 | 41.0 | 41.0 |
| First contents entry | 74.4 | 74.7 | 74.3 |
| Numbered heading | 203.4 | 203.4 | 203.5 |
| First text on numbered opening | 329.4 | 329.4 | 329.3 |
| Unnumbered heading | ~205 | 205.6 | 205.5 |
| Ordinary prose after unnumbered heading | ~257 | 257.3 | 257.3 |
| Part title | ~236 | 236.0 | 235.5 |

The 40 pt titles use uppercase display. A 24 pt subtitle, when supplied, sits below the title, followed by four inches of space before the 20 pt author. The example has no subtitle, so the layout reserves its line. Copyright uses 10 pt single-spaced text. The shorter CC BY notice and test ISBN take four lines instead of six, leaving about 26 pt more white space at the bottom. No text was added to fill the gap. The contents heading is centered and the entries retain their column alignment. The example ODT now enables the full front matter, references EB Garamond, and uses 12 pt single spacing on 6.13 × 9.25 inch pages with equal side margins. It retains one master page. PDF keeps its existing trim, bleed, running heads and facing margins. No schema changes or copied page styles.

Writer adds adjacent paragraph margins, so the exporter subtracts the opening paragraph’s top margin from the gap below the heading. Typst collapses the adjacent block spacing. These choices keep the two opening positions close while letting body text reflow independently.
