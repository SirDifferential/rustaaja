# I Shouldn't Have Robbed a God

By **Jesse Kaukonen** · Wanderer’s Journal, book two · [Author website](https://jessekaukonen.net)

This example contains the complete compiled prose of the novel. It uses three markup tags. `[emphasis]` marks italic phrases, `[epigraph]` groups quoted passages and their attributions, and `[strong]` preserves a single bold expression and the two appendix labels.

The [manifest](structure.toml) starts with a synopsis of *To Rob a God*. The two narrative parts contain ten and twelve numbered chapters. The dedication lives in [dedication.txt](dedication.txt). Bloopers and Appendix are separate back matter chapters. Chapter selections use decimal numbers even when the full book prints number words.

## Try it

From this directory with the compiler on PATH, run

```sh
rustaaja-cli validate --all-export-profiles --strict
rustaaja-cli stats --by-chapter
rustaaja-cli build pdf
rustaaja-cli build all
rustaaja-cli build odt
rustaaja-cli build odt --chapters 1-2
rustaaja-cli build epub --chapters 1-3 --strict
```

See the [export dependencies](../../README.md#export-dependencies). The paperback embeds the bundled EB Garamond fonts. Install them locally for Writer. The ODT references the family by name, which produces `W0503`. Omit `--strict` when building this ODT. All outputs live under `build/`.

The full ODT uses single-spaced 12 pt type on 6.13 × 9.25 inch pages, with centered front matter and a native contents index. In Writer, use **Tools → Update → All Indexes and Tables** to populate page numbers. Chapter selections skip the front matter. Save edits in a separate copy.

## Edition notes

This is a typesetting example. The paperback and ODT use a synthetic test ISBN. Replace it with an assigned ISBN before publication. The full EPUB includes the supplied cover. Both EPUB and ODT include six illustrations and maps plus seven pages of the *Waterfall Dance* score. The EPUB places each image in a separate document and fits the entire image within the reader viewport where supported.

The paperback centers [The Golden City map](manuscript/part-one/chapter-06/scene-02.txt) within the margins using `fullpage-fit`. The other plates use a proportional center crop to fill each page through the bleed. The compact demo illustrations yield 144.6–159 ppi at this size. The [paperback profile](export-profiles/paperback.toml) sets a lower minimum for this example.

```toml
[images]
minimum_ppi = 100
```

The six JPEGs produce `W0504` warnings below the recommended 300 ppi. Use `build pdf` or `build all` without `--strict` to publish them. Strict mode blocks publication on warnings. For production, remove this override to restore the 300 ppi default, replace the six JPEG plates with higher-resolution grayscale originals and review the crops. The score already meets the resolution requirement.

The prose retains its source capitalization, punctuation and visible URLs. The conversion reorganized headings, scene boundaries, separators and styling for the compiler. Page layout and line wrapping vary by format.

## Attribution and license

*I Shouldn't Have Robbed a God*, text © Jesse Kaukonen. The author confirmed corporate ownership of the supplied images. The novel text, cover, maps, illustrations and seven score images are shared under [Creative Commons Attribution 4.0 International](https://creativecommons.org/licenses/by/4.0/). Credit Jesse Kaukonen for the text. The book credits Joel Laakkonen for four illustrations and Jussi Päivinen for composing *Waterfall Dance*. Preserve these credits, link to the license and indicate any changes when sharing an adaptation.

The cover and six interior JPEGs retain the exact bytes from the supplied edition. The score PNGs were losslessly re-encoded as opaque grayscale. No artwork was upscaled.

The unmodified EB Garamond fonts are distributed separately under the [SIL Open Font License 1.1](assets/fonts/OFL.txt).
