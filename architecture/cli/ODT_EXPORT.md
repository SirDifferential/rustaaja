# Editable ODT

Install the [ODT tools and schemas](../../README.md#odt-schemas). Run `rustaaja-cli build odt` to create `build/odt.odt`. For a critique copy, use `rustaaja-cli build odt --chapters 1-2`. Save edits separately and merge them into the source files manually. Rebuilding replaces the generated file.

## Page setup

The default profile uses A4 with 25 mm margins, 12 pt double-spaced text, zero first-line indent and the editor’s default font. The [illustrated example](../../examples/wanderers-journal-2/export-profiles/odt.toml) uses a smaller page, single spacing and EB Garamond. Set `[page]` width and height and `[margins]` left, right, top and bottom using physical units. Leave positive space for the text.

The exporter references named fonts by family. Install them on each editing machine. Warning `W0503` means a font is referenced without embedding. Writer pagination can vary between machines and versions.

## Front matter and contents

Generated pages are off by default. Include any of these switches in your ODT profile.

```toml
[frontmatter]
half_title = true
title_page = true
copyright = true
dedication = true
table_of_contents = true
```

In LibreOffice Writer, use **Tools → Update → All Indexes and Tables** to populate page numbers and refresh edited headings. The index follows the native outline. A chapter selection omits the index, part headings, front matter and back matter.

## Layout

One master page and reusable paragraph and character styles keep the document editable. Generated front matter is centered and the index retains its hierarchy. Numbered chapters use a larger opening gap than named sections. See [opening measurements](../print.md#page-openings).

Each chapter starts on a new page. In a multi-part book each part title has its own page. Opening art follows a single heading. Full-page images fit within the text area without cropping. For `fullpage-fit`, use the requested width as a maximum and put half the unused height above the centered image paragraph. Reserve 3 pt for the frame baseline when height limits the image. In-flow images follow the manuscript order with proportional sizing and optional captions.

The exporter checks the package, embedded resources and XML against the local [ODF 1.3](https://docs.oasis-open.org/office/OpenDocument/v1.3/) schemas before publication.
