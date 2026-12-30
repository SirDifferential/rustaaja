use super::*;

fn gutter(count: usize) -> f64 {
    match count {
        0..=150 => 27.,
        151..=300 => 36.,
        301..=500 => 45.,
        501..=700 => 54.,
        _ => 63.,
    }
}
fn close(a: f64, b: f64) -> bool {
    (a - b).abs() < 0.002
}
fn matches_box(value: &Value, expected: [f64; 4]) -> bool {
    value.as_array().is_some_and(|v| {
        v.len() == 4
            && v.iter()
                .zip(expected)
                .all(|(x, n)| x.as_f64().is_some_and(|f| close(f, n)))
    })
}
fn roman(mut n: usize) -> String {
    let mut s = String::new();
    for (v, glyph) in [
        (1000, "m"),
        (900, "cm"),
        (500, "d"),
        (400, "cd"),
        (100, "c"),
        (90, "xc"),
        (50, "l"),
        (40, "xl"),
        (10, "x"),
        (9, "ix"),
        (5, "v"),
        (4, "iv"),
        (1, "i"),
    ] {
        while n >= v {
            s.push_str(glyph);
            n -= v;
        }
    }
    s
}
struct Word<'a> {
    x: f64,
    y: f64,
    right: f64,
    bottom: f64,
    text: &'a str,
}
fn words(tsv: &str, count: usize) -> Result<Vec<Vec<Word<'_>>>> {
    let mut pages: Vec<Vec<_>> = (0..count).map(|_| vec![]).collect();
    for row in tsv.lines().filter(|l| l.starts_with("5\t")) {
        let fields: Vec<_> = row.splitn(12, '\t').collect();
        let bad = || invalid("invalid Poppler text coordinates");
        if fields.len() != 12 {
            return Err(bad());
        }
        let n = fields[1]
            .parse::<usize>()
            .ok()
            .filter(|n| *n > 0 && *n <= count)
            .ok_or_else(bad)?;
        let number = |i: usize| fields[i].parse::<f64>().map_err(|_| bad());
        let (x, y) = (number(6)?, number(7)?);
        pages[n - 1].push(Word {
            x,
            y,
            right: x + number(8)?,
            bottom: y + number(9)?,
            text: fields[11],
        });
    }
    Ok(pages)
}

impl Proof {
    fn provider(&self, count: usize, warnings: &mut Vec<Diagnostic>) -> Result<()> {
        let g = self.g;
        let rounded = count.next_multiple_of(2);
        if rounded < 24 {
            return Err(invalid(format!(
                "{} has {count} pages, KDP requires at least 24 after rounding to even",
                if self.partial { "selection" } else { "book" }
            )));
        }
        if !(288.0..=612.0).contains(&g.width) || !(432.0..=841.68).contains(&g.height) {
            return Err(invalid("paperback trim outside KDP size limits"));
        }
        if close(g.width, 442.08) && close(g.height, 663.12) {
            if rounded > 828 {
                return Err(invalid(
                    "black-on-white 6.14 × 9.21 trim allows at most 828 pages",
                ));
            }
        } else {
            warning(
                warnings,
                "confirm the maximum page count for this trim and paper before publication",
            )
        }
        if g.bleed != [0.; 4]
            && g.bleed
                .iter()
                .zip([0., 9., 9., 9.])
                .any(|(v, n)| !close(*v, n))
        {
            return Err(invalid(
                "KDP bleed must be 0.125in on top, bottom and outside only, or zero throughout",
            ));
        }
        let minimum = gutter(rounded);
        if g.margin[0] < minimum {
            return Err(invalid(format!(
                "at {rounded} pages the inner margin must be at least {}in",
                minimum / 72.
            )));
        }
        if g.margin[1..].iter().any(|&v| v < 18.) {
            return Err(invalid(
                "outer and vertical trim margins must be at least 0.25in",
            ));
        }
        Ok(())
    }

    fn resources(&self, dir: &Path, warnings: &mut Vec<Diagnostic>) -> Result<()> {
        let font_data = output(dir, "pdffonts", &["book.pdf"])?;
        let mut names = BTreeSet::new();
        for row in String::from_utf8_lossy(&font_data).lines().skip(2) {
            let fields: Vec<_> = row.split_whitespace().collect();
            let n = fields.len();
            if n < 8 || fields[n - 5..n - 2] != ["yes", "yes", "yes"] {
                return Err(invalid("expected embedded, subset, Unicode-mapped fonts"));
            }
            let name = fields[0]
                .split_once('+')
                .ok_or_else(|| invalid("missing subset name"))?
                .1;
            names.insert(name.to_string());
        }
        if names != self.fonts {
            return Err(invalid(format!(
                "unexpected font embedding: expected {:?}, found {names:?}",
                self.fonts
            )));
        }
        let mut images = 0;
        for row in String::from_utf8_lossy(&output(dir, "pdfimages", &["-list", "book.pdf"])?)
            .lines()
            .skip(2)
        {
            let fields: Vec<_> = row.split_whitespace().collect();
            if matches!(fields.get(2), Some(&"mask" | &"smask")) {
                return Err(invalid(format!(
                    "image on page {} has a transparency mask. Flatten onto an opaque background and remove the alpha channel before printing",
                    fields[0]
                )));
            }
            if fields.len() < 16
                || fields[2] != "image"
                || !matches!(fields[6], "1" | "3" | "4")
                || fields[10] == "[inline]"
            {
                return Err(invalid("expected embedded grayscale or color images"));
            }
            let ppi = fields[12]
                .parse::<u32>()
                .unwrap_or(0)
                .min(fields[13].parse().unwrap_or(0));
            if ppi < self.minimum_ppi {
                return Err(invalid(format!(
                    "image on page {} has only {ppi} effective ppi, minimum {}",
                    fields[0], self.minimum_ppi
                )));
            }
            if ppi > 600 {
                warning(
                    warnings,
                    format!(
                        "image on page {} exceeds the recommended 600 ppi ({ppi} ppi)",
                        fields[0]
                    ),
                )
            }
            images += 1;
        }
        let expected: usize = self
            .chunks
            .iter()
            .map(|c| {
                usize::from(c["kind"] == "plate")
                    + c["blocks"]
                        .as_array()
                        .unwrap()
                        .iter()
                        .filter(|b| b.get("path").is_some())
                        .count()
            })
            .sum();
        if images != expected {
            return Err(invalid(format!(
                "expected {expected} placed images, found {images}"
            )));
        }
        Ok(())
    }

    fn plate(&self, dir: &Path, page: &Value, c: &Value, side: usize) -> Result<()> {
        let obj = page["contents"][0]
            .as_str()
            .and_then(|s| s.split_whitespace().next())
            .ok_or_else(|| invalid("missing plate content stream"))?;
        let data = output(
            dir,
            "qpdf",
            &[
                &format!("--show-object={obj}"),
                "--filtered-stream-data",
                "book.pdf",
            ],
        )?;
        let stream = String::from_utf8_lossy(&data);
        let img = &c["image"];
        let expected = [
            img["w"].as_f64().unwrap(),
            0.,
            0.,
            img["h"].as_f64().unwrap(),
            img["x"][side].as_f64().unwrap(),
            self.g.sheet().1 - img["h"].as_f64().unwrap() - img["y"].as_f64().unwrap(),
        ];
        let tokens: Vec<_> = stream.split_whitespace().collect();
        if !tokens.windows(7).any(|w| {
            w[6].starts_with("cm")
                && w.iter()
                    .zip(expected)
                    .all(|(v, n)| v.parse::<f64>().is_ok_and(|f| close(f, n)))
        }) {
            return Err(invalid(format!(
                "incorrect crop or image scaling on page {}",
                page["pageposfrom1"]
            )));
        }
        Ok(())
    }

    pub fn verify(&self, dir: &Path, warnings: &mut Vec<Diagnostic>) -> Result<()> {
        output(dir, "qpdf", &["--check", "book.pdf"])?;
        let pdf = objects(dir, "book.pdf")?;
        let objects = &pdf["qpdf"][1];
        let pages = pdf["pages"]
            .as_array()
            .filter(|p| !p.is_empty())
            .ok_or_else(|| invalid("empty PDF"))?;
        if pdf["qpdf"][0]["pdfversion"] != "1.7"
            || pdf["encrypt"]["encrypted"] != false
            || objects["trailer"]["value"].get("/Info").is_some()
            || objects.as_object().unwrap().values().any(|o| {
                [
                    "/Metadata",
                    "/Annots",
                    "/Outlines",
                    "/StructTreeRoot",
                    "/OCProperties",
                ]
                .iter()
                .any(|s| o["value"].get(s).is_some())
                    || o["stream"]["dict"]["/Type"] == "/Metadata"
            })
        {
            return Err(invalid(
                "expected untagged PDF 1.7 without encryption, metadata, annotations, layers or outlines",
            ));
        }
        if fs::metadata(dir.join("book.pdf"))
            .map_err(|_| invalid("cannot measure PDF"))?
            .len()
            > 650_000_000
        {
            return Err(invalid("PDF exceeds 650 MB"));
        }
        self.provider(pages.len(), warnings)?;
        self.resources(dir, warnings)?;
        let info = output(
            dir,
            "pdfinfo",
            &[
                "-box",
                "-f",
                "1",
                "-l",
                &pages.len().to_string(),
                "book.pdf",
            ],
        )?;
        if String::from_utf8_lossy(&info).matches("TrimBox:").count() != pages.len() {
            return Err(invalid("Poppler could not inspect all page boxes"));
        }
        let data = output(dir, "pdftotext", &["-tsv", "book.pdf", "-"])?;
        let text = std::str::from_utf8(&data).map_err(|_| invalid("invalid PDF text encoding"))?;
        let words = words(text, pages.len())?;
        if self.markers.len() != self.chunks.len()
            || self.markers.windows(2).any(|w| w[0].page >= w[1].page)
        {
            return Err(invalid("missing or overlapping page anchors"));
        }
        let mut contents = vec![];
        let mut targets = vec![];
        for (c, m) in self.chunks.iter().zip(&self.markers) {
            if m.page == 0
                || m.page > pages.len()
                || c["id"] != m.id
                || c["parity"] == "odd" && m.page % 2 == 0
                || c["parity"] == "even" && m.page % 2 == 1
            {
                return Err(invalid(format!(
                    "incorrect section start at page {}",
                    m.page
                )));
            }
            if c["kind"] == "part" || c["kind"] == "chapter" {
                targets.push(m.n)
            }
        }
        let g = self.g;
        let (width, height) = g.sheet();
        let mut reset = 1;
        let mut front = self.chunks[0]["front"] == true;
        let mut chunk = None;
        let mut next = 0;
        for (index, page) in pages.iter().enumerate() {
            let n = index + 1;
            let bad = |reason: &str| invalid(format!("PDF page {n}: {reason}"));
            let dict = &objects[format!(
                "obj:{}",
                page["object"]
                    .as_str()
                    .ok_or_else(|| bad("missing page dictionary"))?
            )]["value"];
            let verso = g.facing && n % 2 == 0;
            let side = usize::from(verso);
            let left = g.bleed[side];
            let media = [0., 0., width, height];
            if !matches_box(&dict["/MediaBox"], media)
                || !matches_box(
                    dict.get("/TrimBox").unwrap_or(&dict["/MediaBox"]),
                    [left, g.bleed[3], left + g.width, g.bleed[3] + g.height],
                )
                || ["/CropBox", "/BleedBox"]
                    .iter()
                    .any(|key| dict.get(key).is_some_and(|v| !matches_box(v, media)))
            {
                return Err(bad("incorrect media, trim, crop or bleed geometry"));
            }
            let start = self.markers.get(next).filter(|m| m.page == n);
            if let Some(marker) = start {
                let c = &self.chunks[next];
                if c["reset"] == true {
                    reset = n
                }
                front = c["front"] == true;
                if marker.n != n - reset + 1 {
                    return Err(bad("counter disagrees with section anchor"));
                }
                chunk = Some(c);
                next += 1;
            }
            let logical = n - reset + 1;
            let roman = front && self.roman;
            if page["label"]["/S"] != if roman { "/r" } else { "/D" }
                || page["label"]["/St"] != logical
            {
                return Err(bad("incorrect logical page label"));
            }
            let list = &words[index];
            let empty = list.is_empty() && page["images"].as_array().is_some_and(Vec::is_empty);
            if empty {
                if (start.is_some() && !chunk.is_some_and(|c| c["kind"] == "blank"))
                    || !self
                        .markers
                        .get(next)
                        .is_some_and(|m| m.page == n + 1 && !self.chunks[next]["parity"].is_null())
                {
                    return Err(bad("unexpected blank page"));
                }
                continue;
            }
            let c = chunk.ok_or_else(|| bad("unexpected leading content"))?;
            if c["kind"] == "plate" {
                if !list.is_empty() || start.is_none() {
                    return Err(bad("illustration page has extra content"));
                }
                self.plate(dir, page, c, side)?;
                continue;
            }
            if c["kind"] == "part" && start.is_none() {
                return Err(bad("part heading exceeds one page"));
            }
            let mut footer = String::new();
            let mut header = String::new();
            let mut body = String::new();
            let right = left + g.width - g.margin[1 - side];
            let outer = if g.bleed == [0.; 4] { 18. } else { 27. };
            for w in list {
                if w.x + 0.1
                    < if verso {
                        outer
                    } else {
                        gutter(pages.len().next_multiple_of(2))
                    }
                    || w.right - 0.1
                        > width
                            - if verso {
                                gutter(pages.len().next_multiple_of(2))
                            } else {
                                outer
                            }
                    || w.y < outer - 0.1
                    || w.bottom > height - outer + 0.1
                {
                    return Err(bad("text outside print safety margins"));
                }
                if w.bottom < g.bleed[2] + g.margin[2] - 1. {
                    header.push_str(w.text)
                } else if w.y > height - g.bleed[3] - g.margin[3] + 1. {
                    footer.push_str(w.text)
                } else {
                    body.push_str(w.text);
                    if c["kind"] == "toc" && (w.right - right).abs() < 0.15 {
                        if let Ok(number) = w.text.parse::<usize>() {
                            contents.push(number)
                        }
                    }
                }
            }
            let folio = if c["number"] != true {
                String::new()
            } else if roman {
                self::roman(logical)
            } else {
                logical.to_string()
            };
            if footer != folio {
                return Err(bad("missing or unexpected printed folio"));
            }
            let expected = c[if n % 2 == 1 { "recto" } else { "verso" }]
                .as_str()
                .unwrap_or("");
            if compact(&header) != compact(expected) {
                return Err(bad("running head mismatch or insufficient clearance"));
            }
            if body.is_empty() && page["images"].as_array().unwrap().is_empty() {
                return Err(bad("page contains only running furniture"));
            }
            if start.is_some() {
                if let Some(title) = c["title"].as_str() {
                    if !compact(&body).starts_with(&compact(title)) {
                        return Err(bad("heading does not match the section anchor"));
                    }
                }
            }
        }
        if self.toc && contents != targets {
            return Err(invalid(format!(
                "printed TOC numbers {contents:?} differ from heading labels {targets:?}"
            )));
        }
        Ok(())
    }
}
fn compact(s: &str) -> String {
    s.chars()
        .filter(|c| !c.is_whitespace() && *c != '\u{ad}')
        .collect()
}
