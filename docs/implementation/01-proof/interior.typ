// Isolated layout trial. Inputs are fixed synthetic content.
#let standard = sys.inputs.at("trim", default: "standard") == "standard"
#let w = if standard { 6.14in } else { 6.13in }
#let h = if standard { 9.21in } else { 9.25in }
#let bleed = 0.125in
#let body = sys.inputs.at("family", default: "EB Garamond")
#set document(date: none)
#set text(font: body, size: 11pt, lang: "en", fallback: false, hyphenate: true, top-edge: 0.8em, bottom-edge: -0.2em)
#set par(justify: true, first-line-indent: 1em, spacing: 0.2em, leading: 0.2em)
#set page(width: w, height: h, binding: left,
  margin: (inside: 0.76in, outside: 0.40in, y: 0.75in),
  bleed: (inside: 0pt, outside: bleed, y: bleed),
  numbering: "i", footer: none)
#let folio = context align(center, text(size: 9pt, counter(page).display()))
#let running = context align(center, text(size: 9pt, if calc.odd(here().page()) {
  [A. Reed]
} else { [The Tide Clock] }))
#let title(s) = align(center, text(size: 18pt, s))
#let row(name, dest) = context {
  let n = counter(page).at(dest).first()
  grid(columns: (1fr, auto), name, str(n))
}
#v(20%)
#title[The Tide Clock]
#pagebreak()
#set page(footer: folio)
#title[Contents]
#v(2em)
#row([Part One], <part>)
#row([Chapter One], <first>)
#row([Interlude], <interlude>)
#row([Part Two], <second>)
#pagebreak()
#set page(numbering: "1", footer: none)
#counter(page).update(1)
#v(25%)
#title[Part One] <part>
#pagebreak()
#title[Chapter One] <first>
#pagebreak()
#set page(background: image("proof.png", width: 100%, height: 100%, fit: "cover"))
#box[]
#pagebreak()
#set page(background: none, header: running, footer: folio)
#smallcaps[The keeper] folded the chart. “Is that *our _last_ bell*?” An answer came from the quay — three notes, then silence…

The log read #text(font: "DejaVu Serif")[███] beside the date. Every morning, she wound the clock and checked its hands against the tide.
#v(1em)
#block(width: 8em)[Extraordinary international navigation instruments require considerable recalibration.]
#pagebreak()
#title[Interlude] <interlude>
#v(1em)
The tide turned at noon.
#set page(header: none, footer: none)
#pagebreak(to: "odd", weak: true)
#v(25%)
#title[Part Two] <second>
