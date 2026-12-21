# I Shouldn't Have Robbed a God

By **Jesse Kaukonen** · Wanderer’s Journal, book two · [Author website](https://jessekaukonen.net)

This example contains the complete compiled prose of the novel. It uses three markup tags. `[emphasis]` marks italic phrases, `[epigraph]` groups quoted passages and their attributions, and `[strong]` preserves a single bold expression and the two appendix labels.

The [manifest](structure.toml) starts with a synopsis of *To Rob a God*. The two narrative parts contain ten and twelve numbered chapters. The dedication lives in [dedication.txt](dedication.txt). Bloopers and Appendix are separate back matter chapters. Chapter selections use decimal numbers even when the full book prints number words.

## Try it

From this directory with the compiler on PATH, run

```sh
novel validate --all-export-profiles --strict
novel stats --by-chapter
novel build all --strict
novel build odt --chapters 1-2 --strict
novel build all --chapters 1-3 --strict
```

See the [repository README](../../README.md) for build dependencies. The paperback uses the bundled EB Garamond fonts. The ODT profile omits generated front matter for editing. All outputs live under `build/`.

## Edition notes

This is a typesetting example. The paperback identifier is a synthetic test value. Replace it with an assigned ISBN before publication. Thirteen labeled grayscale pages stand in for six illustrations and maps and seven pages of *Waterfall Dance*. The original cover, artwork and score are excluded from this public edition.

The prose retains its source capitalization, punctuation and visible URLs. The conversion reorganized headings, scene boundaries, separators and styling for the compiler. Page layout and line wrapping vary by format.

## Attribution and license

*I Shouldn't Have Robbed a God*, text © Jesse Kaukonen. The novel text and the example’s layout placeholders are shared under [Creative Commons Attribution 4.0 International](https://creativecommons.org/licenses/by/4.0/). Credit Jesse Kaukonen, link to the license and indicate changes when sharing an adaptation.

The unmodified EB Garamond fonts are distributed separately under the [SIL Open Font License 1.1](assets/fonts/OFL.txt).
