# Reflowable EPUB 3

Run `rustaaja-cli build epub` to create `build/epub.epub`. To export only a chapter range, use `rustaaja-cli build epub --chapters 1-3`. Full and partial builds require [EPUBCheck](../../README.md#epubcheck-for-epub).

## Reading order

A full book includes the supplied cover, enabled front matter, chapters in manifest order and back matter. Add an existing cover under `[cover]` with `image = "assets/images/cover.jpg"`. A partial export omits the cover and generated pages. All books contain a navigation document. Only full builds with `frontmatter.table_of_contents` enabled show it in the reading order.

Navigation links to part and chapter headings, including named back matter. A single part has no visible heading. A chapter with opening illustrations begins with its heading, then each plate has its own document. The heading appears once.

## Text and illustrations

Normal text uses the reader’s font and size. [Profile styles](STYLE_SYSTEM.md) can assign fonts to specific passages. Reading systems may override fonts, CSS, viewport fitting, pagination and page breaks. The cover, `fullpage` and `fullpage-fit` share a dedicated document layout for each image. Each image requests 100% width by default, including images smaller than the screen. A `fullpage-fit` width can reduce that percentage. The viewport limits the height and the image stays centered on both axes with its aspect ratio intact. In-flow images use proportional widths and optional captions. Include alternate text in the [image directive](MARKUP_LANGUAGE.md#image-directive).

Set `max_content_bytes` under `[epub]` to change the soft XHTML document size target of 250,000 UTF-8 bytes. The exporter splits between blocks and reopens surrounding styles. A single paragraph may exceed the target and trigger `W0501`.

## Metadata and validation

The profile ISBN supplies the identifier when present. Otherwise the compiler creates a deterministic UUIDv8 from the title, subtitle, author, language and edition. Partial builds share this identifier. The modified timestamp uses the publication date at midnight UTC or 2000-01-01 UTC for repeatability. An unknown publication date stays absent.

The package targets [EPUB 3.3](https://www.w3.org/TR/epub-33/) with the required package version attribute `3.0`. The compiler verifies the archive, navigation, references and selected assets before publication. EPUBCheck warnings appear as `W0502`. Use `--strict` to block publication on warnings.
