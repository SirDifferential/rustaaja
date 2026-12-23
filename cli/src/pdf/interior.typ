// Fixed program. All manuscript strings, styles and paths arrive as JSON data.
#let book = json("plan.json")
#let g = book.geometry
#let side(inner, outer, top, bottom) = if g.facing {
  (inside: inner * 1pt, outside: outer * 1pt, top: top * 1pt, bottom: bottom * 1pt)
} else {
  (left: inner * 1pt, right: outer * 1pt, top: top * 1pt, bottom: bottom * 1pt)
}
#set document(date: none)
#set page(width: g.width * 1pt, height: g.height * 1pt, binding: left,
  margin: side(..g.margin), bleed: side(..g.bleed),
  numbering: if book.roman { "i" } else { "1" }, footer: none)
#set text(font: book.font, fallback: false, size: book.size * 1pt, lang: book.lang,
  hyphenate: book.hyphenate, top-edge: 0.8em, bottom-edge: -0.2em)
// Positions are measured from the trim, excluding bleed. Typst uses an em
// box, so allow for the ascenders above its top edge.
#let drop-to(y) = v(y - g.margin.at(2) * 1pt)
#let head(s, size: 24pt, after: 0pt) = {
  set text(size: size, hyphenate: false)
  set par(leading: 0.305em)
  block(width: 100%, above: 0pt, below: after, align(center, s))
}
#let mark(id) = [#metadata(id)#label(id)]
#let folio = context {
  let left-side = calc.odd(here().page()) == (book.position == "inner")
  let pos = if book.position == "center" { center } else if left-side { left } else { right }
  align(pos, text(size: 9pt, counter(page).display()))
}
#let running(c) = context {
  let s = if calc.odd(here().page()) { c.recto } else { c.verso }
  align(center, text(size: 9pt, hyphenate: false, s))
}
#let plate(img) = context box(width: 100%, height: 100%, clip: true,
  place(top + left, dx: img.x.at(if g.facing and calc.even(here().page()) { 1 } else { 0 }) * 1pt, dy: img.y * 1pt,
    image(img.path, width: img.w * 1pt, height: img.h * 1pt, fit: "stretch")))
#let run(r) = {
  if r == none { return linebreak() }
  let s = text(font: r.font, size: r.size * 1pt, baseline: r.shift * 1pt, style: if r.italic { "italic" } else { "normal" },
    weight: if r.bold { "bold" } else { "regular" }, fill: luma(r.color), tracking: r.track * 1em,
    features: if r.caps { ("smcp",) } else { () }, r.value)
  if r.under { s = underline(stroke: 0.75pt, s) }
  if r.strike { s = strike(stroke: 0.75pt, s) }
  if r.bg != none { s = highlight(fill: luma(r.bg), s) }

  s
}
#let paragraph(b) = {
  let pos = if b.align == "center" { center } else if b.align == "right" { right } else { left }
  set text(size: b.size * 1pt)
  set par(justify: b.align == "justify", leading: (b.line - 1) * 1em,
    first-line-indent: 0pt)
  block(width: 100%, above: b.before * 1pt, below: b.after * 1pt + (b.line - 1) * 1em,
    inset: (left: b.left * 1pt, right: b.right * 1pt),
    align(pos, h(b.indent * 1pt) + b.runs.map(run).join()))
}
#let item(b) = {
  if b.kind == "para" { paragraph(b) }
  else if b.kind == "space" { v(b.gap * 1pt, weak: true) }
  else {
    block(width: 100%, breakable: false, sticky: b.kind != "image",
      above: b.before * 1pt, below: b.after * 1pt, align(center, {
        if b.kind == "rule" { line(length: b.width * 1pt, stroke: 0.75pt) }
        else {
          image(b.path, width: b.width * 1pt)
          if b.caption != none { parbreak(); text(b.caption) }
        }
      }))
  }
}
#for (i,c) in book.chunks.enumerate() {
  let prelim = if i == 0 { c.front } else { book.chunks.at(i - 1).front }
  set page(header: none, footer: none, background: none,
    numbering: if prelim and book.roman { "i" } else { "1" })
  if i > 0 or c.parity == "even" { pagebreak(to: c.parity, weak: true) }
  set page(numbering: if c.front and book.roman { "i" } else { "1" },
    header: if c.recto != none { running(c) },
    footer: if c.number { folio },
    background: if c.kind == "plate" { plate(c.image) })
  if c.reset { counter(page).update(1) }
  mark(c.id)
  if c.kind == "plate" or c.kind == "blank" { box[] }
  else if c.kind == "toc" {
    set par(spacing: 0.42em)
    drop-to(46pt)
    head("Contents")
    v(7pt)
    for row in book.toc {
      context {
        let n = counter(page).at(label(row.id)).first()
        grid(columns: (1fr, auto), column-gutter: 1em,
          pad(left: row.depth * 1em, text(row.title)), str(n))
      }
    }
  } else {
    if c.kind in ("half", "title") {
      drop-to(if c.kind == "half" { 187pt } else { 43pt })
      head(c.title, size: 40pt)
      if c.kind == "title" {
        let (subtitle, author, publisher) = c.lines
        if subtitle != "" { v(10pt); head(subtitle) }
        v(if subtitle == "" { 329.5pt } else { 295.5pt })
        head(author, size: 20pt)
        if publisher != "" { v(6pt); head(publisher, size: 12pt) }
      }
    } else if c.kind == "copyright" {
      drop-to(368pt)
      head(c.lines.join(linebreak()), size: 10pt)
    } else if c.kind == "part" {
      drop-to(241pt)
      head(c.title)
    } else if c.kind == "chapter" {
      drop-to(if c.numbered { 208.4pt } else { 210.6pt })
      // Block margins collapse with the first paragraph's own spacing.
      head(c.title, after: if c.numbered { 99.3pt } else { 25pt })
    } else if c.kind == "dedication" and c.title != none {
      drop-to(229pt)
      head(c.title, after: 22pt)
    }
    for b in c.blocks { item(b) }
  }
}
