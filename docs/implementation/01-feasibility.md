# Task 01 — Paperback feasibility

**Approved by the author, 2026-12-20.** Task 00 approved. This is a standalone experiment. The author approved the standard profile and recommendations below and authorized Task 02. The initial comparison assumes a left-bound English paperback, black ink, white paper, KDP US, full bleed. Author choice of stock and trim remains open.

## Provider evidence

Checked 2026-12-20. Values in inches use KDP's inch columns. Covers are outside scope.

- [Print Options](https://kdp.amazon.com/en_US/help/topic/G201834180) permits custom paperback widths 4–8.5 and heights 6–11.69. The DOCX paper size 6.13 × 9.25 fits those bounds if interpreted as trim. The nearby listed size is **6.14 × 9.21**. Both qualify as large trim for pricing. Recommend the listed trim for predictable limits. Confirm the exact custom combination in KDP before using it. Do not assign a standard size's maximum to custom trim.
- [Paperback Submission Guidelines](https://kdp.amazon.com/en_US/help/topic/G201857950) give 6.14 × 9.21 limits of 24–828 pages for black on white, 24–776 cream, 24–812 groundwood, 72–600 standard color and 24–828 premium color on white. Round odd totals up for provider checks. Count all pages including blanks. Keep odd numbers on recto and even on verso. Roman preliminaries are allowed. A reset on verso would violate parity. Recommend a counted blank before a recto reset when needed, subject to approval.
- [Trim, bleed and margins](https://kdp.amazon.com/en_US/help/topic/GVBQ3CMEQW3W2VL6) and [paperback formatting](https://kdp.amazon.com/en_US/help/topic/G202145400) specify 0.125 extra on top, bottom and outside only. Use the enlarged size throughout a bleeding interior. Without bleed use trim dimensions. The outside, top and bottom minimum is 0.25 without bleed or 0.375 with bleed from the file edge. Our profile distances start at trim. Keep the existing 0.40 outer and trial 0.75 vertical instead of 0.49 to reserve header space. Verify actual ink clearance including 9 pt running furniture.
- [File preparation](https://kdp.amazon.com/en_US/help/topic/G202145060) and the submission guidelines require single pages, PDF for bleed, no encryption, maximum 650 MB. PDF also works without bleed, where DOC, DOCX, RTF, HTML and TXT are alternatives. PDF/X-1a is preferred. Ordinary PDF is a candidate with no PDF/X or CMYK claim. Embed fonts (full embedding preferred over subsetting), respect 7 pt minimum, embed images, flatten layers and transparency. Keep printer marks, bookmarks, annotations, watermarks and extraneous objects out. KDP discourages metadata, conflicting with PDF_EXPORT's title/author requirement. Recommend omitting PDF metadata for KDP and retaining bibliographic data in the project and printed matter. This exception needs approval.
- [Image guidance](https://kdp.amazon.com/en_US/help/topic/G202169030) and submission specifications call for at least 300 effective pixels/inch after scaling, preferably at most 600 to manage file size. For black ink use grayscale and inspect contrast. Gray backgrounds should have at least 10% fill and lines at least 0.75 pt. Color reproduction requires color ink. Avoid color guarantees. At standard bleed size require at least 1880 × 2838 pixels before allowance for aspect ratio and crop. The smaller reference images would fail at full bleed. Request originals or use smaller in-flow placements.

| Final pages | Minimum inner margin |
|---|---|
| 24–150 | 0.375 |
| 151–300 | 0.50 |
| 301–500 | 0.625 |
| 501–700 | 0.75 |
| 701–828 | 0.875 |

The DOCX left/right interpretation as inner/outer remains provisional. Its 0.76 inner works through 700 pages. Recheck after pagination and fail with the required value when insufficient. Do not silently resize.

## Proof design and acceptance measurements

[Source](01-proof/interior.typ) and [synthetic grayscale test chart](01-proof/proof.png). The nine-page test intentionally fails KDP's minimum length. It is for measurement only. [Typst 0.15](https://typst.app/docs/changelog/0.15.0/) introduced [mirrored bleed and PDF trim geometry](https://typst.app/docs/reference/layout/page/). Test [0.15.1](https://github.com/typst/typst/releases/tag/v0.15.1) with [ordinary PDF 1.7](https://typst.app/docs/reference/pdf/). Try LuaLaTeX only if Typst proves inadequate.

KDP specifies physical page dimensions. The cited guidance does not establish a separate mandatory dictionary entry for each PDF box. Check effective MediaBox, BleedBox and CropBox against the full sheet and TrimBox against the following expected coordinates in points, normalized to the media origin. Inspect raw keys separately.

| Trim | Full sheet | Recto trim | Verso trim |
|---|---|---|---|
| Standard | 451.08 × 681.12 | 0 9 442.08 672.12 | 9 9 451.08 672.12 |
| DOCX candidate | 450.36 × 684 | 0 9 441.36 675 | 9 9 450.36 675 |

| Probe | Expected evidence |
|---|---|
| Labels and contents | Physical pages 1–9 carry i, ii, 1–7. Contents references 1, 2, 5, 7. Check both PDF labels and printed folios. |
| Heading and illustration | Page 4 heading precedes page 5 full-bleed chart. Center crop horizontally without stretching. Expected standard resolution about 317 ppi. |
| Facing pages | Running title on 6 and author on 7, centered folios 4 and 5. No running furniture on title, parts, illustration or parity blank 8. Part two on recto 9. |
| Typography | EB Garamond 11 pt, 13.2 pt baseline step, 11 pt indent. Inspect actual small-cap glyphs, bold italic, automatic hyphenation, Unicode punctuation and three blocks in explicit DejaVu Serif. |
| Repeatability | Compile twice with identical inputs and fixed time. Compare bytes, inspect fonts, annotations, metadata and rendered pages. Pin engine, fonts and platform. A repeated local hash does not guarantee portability. |

## Linux tool decisions

- Use Poppler utilities 24.02.0 for independent box, font, raster and text evidence plus pypdf 7.4.1 for exploratory object inspection only. For production prefer native Rust PDF inspection for page labels and raw box keys plus external Poppler via argv. Decide crate versions at implementation. Do not ship a Python application. Keep external binaries separately installed and report missing or mismatched versions. Review redistribution licenses before bundling binaries or fonts.
- Propose [EPUBCheck 5.2.1](https://github.com/w3c/epubcheck/releases/tag/v5.2.1) with OpenJDK 21.0.13.1 for the EPUB 3.3 contract. Install the complete distribution with its libraries. Confirm rules and version during Task 06. [Newer validator releases](https://github.com/w3c/epubcheck/releases) can target later specifications.
- For ODT propose libxml2 2.9.14 (Ubuntu package 2.9.14+dfsg-1.3ubuntu3.10) with matching xmllint and local [OASIS ODF 1.3 schemas](https://docs.oasis-open.org/office/OpenDocument/v1.3/os/schemas/), no network or external entity loading. Validate manifest and document XML separately, plus ZIP structure, resource and style references. Test [LibreOffice Writer 26.8.3](https://www.libreoffice.org/download/) on Linux with matching fonts and isolated writable profile on a disposable copy. Verify editable text, images and refreshed index. Office conversion alone cannot prove editability.

## Execution record

Ran `command -v`, `fc-list`, `pdfinfo -v`, `java -version`, `dpkg-query -W libxml2` and Python module version checks. Poppler, pypdf, Java and libxml2 present as above. Initially absent were Typst, LuaLaTeX, EB Garamond, EPUBCheck, xmllint and LibreOffice. FFmpeg 6.1.1 created the 2400 × 3000 8-bit grayscale PNG successfully. Run from the proof directory to reproduce the chart in a fresh directory.

```sh
ffmpeg -loglevel error -f lavfi -i 'testsrc=size=2400x3000,format=gray' -frames:v 1 -threads 1 proof.png
```

After permission, installed only the [Typst Linux x86-64 musl archive](https://github.com/typst/typst/releases/download/v0.15.1/typst-x86_64-unknown-linux-musl.tar.xz) and [EB Garamond](https://github.com/google/fonts/tree/main/ofl/ebgaramond) with OFL 1.1 in an isolated workspace folder. No global installation. Verified the archive against the GitHub release digest and both font files against Git blob IDs. Typst 0.15.1 (9dfd3a08) reports normal and italic variable faces, weights 400–800. Retain the font license if redistributing. The project fixture supplies DejaVu Serif explicitly for the block glyphs.

| Input | SHA-256 |
|---|---|
| Typst archive | a6d077d0a95eed5a2eba715b2dae06be954f624ccbf85758a03f389ded33118c |
| Upright | ef9512f92f6d579e5dc75af59a5a4b1b8b47d2eda89e00b954d44520e5369027 |
| Italic | bba2c4499c93c9612b90b9825d32b07da52fce2fe57562a1eb6b833553f93c4e |

Reproduction commands from the proof directory with the verified binary on PATH and FONT_DIR pointing to the two variable fonts. Rendered overview images at 395 pixels and compared rasters at 900 pixels. The proof PDFs below are direct engine output.

```sh
export SOURCE_DATE_EPOCH=1704067200
for trim in standard custom; do
  typst compile --no-pdf-tags --ignore-system-fonts --font-path "$FONT_DIR" --font-path ../../../examples/example-novel/assets/fonts --input "trim=$trim" interior.typ "$trim.pdf"
  pdfinfo -box -f 1 -l 9 "$trim.pdf"
  pdffonts "$trim.pdf"
  pdfimages -list "$trim.pdf"
  pdftotext -layout "$trim.pdf" -
  pdftoppm -scale-to 395 -png "$trim.pdf" "$trim"
done
typst compile --no-pdf-tags --ignore-system-fonts --font-path "$FONT_DIR" --font-path ../../../examples/example-novel/assets/fonts --input trim=standard interior.typ repeat.pdf
cmp standard.pdf repeat.pdf
sha256sum standard.pdf custom.pdf
```

## Measured results

[Standard proof](01-proof/standard.pdf) and [custom proof](01-proof/custom.pdf). Both compiled without warnings. All 18 pages were rendered with Poppler and inspected, including a magnified view of the typography. Independent checks used Python 3.12.3, pypdf 7.4.1 in strict mode and pdfplumber 0.11.11 for text positions.

| Capability | Result |
|---|---|
| Geometry | Passed on every page of both files within 0.001 pt of the table above. MediaBox and TrimBox explicit. CropBox and BleedBox absent as raw keys, both resolving to the full media area. No box rewriting needed. |
| Pagination | Both page-label arrays read i, ii, 1 through 7. Extracted TOC labels matched the physical headings on 3, 4, 7 and 9. Folios ii, 4 and 5 were visible on 2, 6 and 7. |
| Blanks and running heads | First trial leaked running text onto page 8. Switching the page style before a weak odd-page break fixed it. Page 8 rendered white with empty text. The two part pages, title and full-page image had no running text. Pages 6 and 7 carried the correct alternating heads. |
| Crop | Standard image matrix scaled to 544.896 × 681.12 pt with −46.908 pt horizontal translation. Custom measured 547.2 × 684 with −48.42 pt translation. Both retained the 4:5 ratio and filled the sheet edge to edge, at 317 and 316 ppi respectively. Only centered crop tested. |
| Body | Page 6 baseline differences were 13.2 pt, including across paragraphs after adjusting paragraph spacing. First line of the second paragraph began at 48.8 pt versus 37.8 pt for continued lines. The tight test column hyphenated two words. |
| Fonts | All four PDF font resources reported embedded, subset and Unicode mapped. Extracted curly quotes, em dash, ellipsis and all three blocks survived. Small caps rendered visibly. At 11 pt the small-cap sample word measured 33.198 pt versus 27.302 pt with the feature off. The nested bold italic word was 16.885 pt versus 14.795 pt in italic alone. Variable instances share base names, so checking names alone cannot prove weight. These tests do not certify every font's OpenType features. |
| Repeatability | The repeated standard build matched byte for byte with fixed epoch and system font discovery disabled. Standard SHA-256 aa5662490b8e25a048041f8f0cc3fa5b241d119df6b9083f0a71ba87026b5f4f. Custom SHA-256 1fd1663ed5f03a3096f5fac73b51303c8cc3c25b2029385ed7c2ff6bd07ddfbd. |
| File inspection | PDF 1.7, no encryption, annotations or outlines. Poppler 24.02.0 reported a Suspects object type diagnostic on tagged output. The print-only trial used --no-pdf-tags, which removed the diagnostic and loses structural tagging. No PDF/UA claim. |

Typst still writes Creator and XMP with document date disabled. In a separate experiment, cloned each PDF with pypdf PdfWriter, cleared metadata, removed the catalog Metadata entry, called compress_identical_objects(remove_duplicates=False, remove_unreferenced=True), and wrote fresh files. Both passed repeat label, geometry, font and TOC checks. All rendered pixels matched their originals at 900 pixels on the long edge. This establishes feasibility of a metadata-only pass. The linked raw proofs retain the engine metadata. Production should use a reviewed Rust PDF library and revalidate the result. No Python runtime is proposed for the application.

## Approved decision

1. Approve Typst 0.15.1 and Poppler 24.02.0 plus native structural checks as the Linux baseline. LuaLaTeX was unnecessary given the results. Accept subset embedding and ordinary untagged PDF 1.7 for the KDP interior, with metadata removal as a KDP exception to PDF_EXPORT. No outline or interactive links.
2. Approve the standard black-on-white full-bleed profile above, or select custom trim subject to provider confirmation. Use 0.76 inner, 0.40 outer and 0.75 top/bottom measured from trim. Keep the approved body trial, justification and hyphenation, explicit glyph face, no chapter-opening indent, next-page chapters, recto parts, lowercase Roman preliminaries and Arabic reset on recto. Use centered 9 pt alternating heads (author recto, title verso) and centered 9 pt folios. This requires approval for the running furniture choices and parity rule.
3. Accept that the isolated nine-page proofs are below the production minimum. Provider upload and physical print quality remain untested. The example's existing ISBN, fonts and low-resolution image are fixtures. No permission to distribute production font files is inferred. Keep production validation strict. Confirm actual page count, font licensing, image quality and KDP preview before publication.

No application code, private inputs or Rust workspace were used. Cargo formatting, lint and application tests do not apply here. EPUBCheck and ODT tools are proposed dependencies, untested until their milestones. Approval includes the KDP metadata exception and the stated limitations.
