# The Lantern Archive — original example project

Small original manuscript demonstrating schema 1. Run `rustaaja-cli validate --all-export-profiles --strict`, `rustaaja-cli build epub` or `rustaaja-cli build odt` from this directory. The deliberately low-resolution artwork makes `rustaaja-cli build pdf` fail preflight.

- The ordinary Foreword part contains one unnumbered chapter, A Note from the Archivist.
- Expected narrative with default decimal labels begins with Part One — The Signal; Chapter 1; Interlude; Chapter 2 — The Crossing; Part Two — The Light; Chapter 3; back matter The Lantern Song.
- EPUB uses Chapter One, Chapter Two — The Crossing and Chapter Three. The Interlude stays unnumbered.
- The first numbered chapter opens with its heading alone as the TOC target, then a dedicated illustration, then prose without a repeated heading or separator after the illustration. The epigraph font is scoped in EPUB. The letter tests nested strong and emphasis tags. Other scenes exercise escaped brackets and Unicode redaction glyphs. An unregistered alternate.txt contains malformed markup intentionally; report as excluded, do not parse.
- Verse preserves hard lines; radio transmission contains inline emphasis. ODT emphasis changes from italic to underline.
- Try `rustaaja-cli build odt --chapters 1-2` (includes Interlude, omits part headings/front/back/visible TOC). Selecting 2 alone does not include Interlude.
- Artwork is original tiny geometric fixture PNG, intentionally not print resolution. Cover is optional supplied asset, not cover generation. Fonts are unmodified DejaVu faces distributed with their copyright/license notice; used only as example assets, not proposed final book fonts. Check real font rights yourself.
- Paperback geometry follows the approved starter profile. The ISBN is synthetic. Supply production fonts, images and an assigned ISBN before publication.
