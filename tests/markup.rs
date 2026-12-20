use novel::{Severity, markup::*, project::profile::Registry};

fn registry() -> Registry {
    toml::from_str(
        r#"
[tags.s]
kind="inline"
[tags.radio-2]
kind="inline"
[tags.note]
kind="block"
[tags.verse]
kind="block"
whitespace="preserve-lines"
"#,
    )
    .unwrap()
}

fn parse_str(input: &str) -> Parsed {
    parse("sample.txt", input.as_bytes(), &registry())
}
fn valid(input: &str) -> Scene {
    let parsed = parse_str(input);
    assert!(
        parsed.diagnostics.is_empty(),
        "{input:?}: {:?}",
        parsed.diagnostics
    );
    parsed.scene.unwrap()
}
fn paragraph(block: &Block) -> &[Inline] {
    match &block.kind {
        BlockKind::Paragraph(items) => items,
        _ => panic!("expected paragraph"),
    }
}
fn plain(items: &[Inline]) -> String {
    let mut result = String::new();
    for item in items {
        match &item.kind {
            InlineKind::Text { text, .. } => result.push_str(text),
            InlineKind::Styled { children, .. } => result.push_str(&plain(children)),
            InlineKind::HardLineBreak => result.push('\n'),
        }
    }
    result
}

#[test]
fn nested_custom_tags_and_whitespace() {
    let input =
        "  A\t [s]  B [radio-2] C [/radio-2] D [/s]  E\t\n \t\n\n [s]a[/s][radio-2]b[/radio-2]c  ";
    let s = valid(input);
    assert_eq!(s.blocks.len(), 2);
    let p = paragraph(&s.blocks[0]);
    assert_eq!(plain(p), "A B C D E");
    assert_eq!(plain(paragraph(&s.blocks[1])), "abc");
    assert!(
        matches!(&p[2].kind,InlineKind::Styled{name,children} if name=="s" && matches!(&children[1].kind,InlineKind::Styled{name,..} if name=="radio-2"))
    );
    assert_eq!(&input[p[1].span.start_byte..p[1].span.end_byte], "\t ");
    assert_eq!(plain(&p[1..2]), " ");
    assert_eq!(
        &input[p[2].span.start_byte..p[2].span.end_byte],
        "[s]  B [radio-2] C [/radio-2] D [/s]"
    );
}

#[test]
fn escapes_and_unicode_remain_distinct() {
    let input = r#"é é 🦀  ▀█ \[a\] \\ \"\' \--\...--..."#;
    let s = valid(input);
    let p = paragraph(&s.blocks[0]);
    assert_eq!(plain(p), "é é 🦀  ▀█ [a] \\ \"' --...--...");
    let protected: Vec<_> = p
        .iter()
        .filter_map(|n| match &n.kind {
            InlineKind::Text {
                text,
                protected: true,
            } => {
                assert_eq!(&input[n.span.start_byte + 1..n.span.end_byte], text);
                Some(text.as_str())
            }
            _ => None,
        })
        .collect();
    assert_eq!(protected, ["[", "]", "\\", "\"", "'", "--", "..."]);
    let s = valid("\u{00a0}\u{202f}");
    assert_eq!(plain(paragraph(&s.blocks[0])), "\u{00a0}\u{202f}");
}

#[test]
fn lines_and_scalar_offsets() {
    let r = parse_str("é🦀e\u{301}\r\n  beta\r\n\t\r\ngamma\r\n");
    let s = r.scene.unwrap();
    assert_eq!(s.line_starts, [0, 11, 19, 22, 29]);
    assert_eq!(s.blocks.len(), 2);
    assert_eq!(plain(paragraph(&s.blocks[0])), "é🦀e\u{301} beta");
    assert_eq!(r.diagnostics.len(), 1);
    let d = &r.diagnostics[0];
    assert_eq!(d.code, "W0201");
    assert_eq!(d.severity, Severity::Warning);
    let a = d.span.unwrap();
    assert_eq!(
        (
            a.start_byte,
            a.end_byte,
            a.start_line,
            a.start_column,
            a.end_line,
            a.end_column
        ),
        (9, 11, 1, 5, 2, 1)
    );
}

#[test]
fn nested_whitespace_modes_restore_parent() {
    let r = parse_str(
        "before\n [verse] \n[s]one\n  two[/s]\n[note]\nthird\nfourth\n[/note]\nfive\nsix\n[/verse]\nafter\n",
    );
    assert_eq!(r.diagnostics.len(), 1);
    assert_eq!(r.diagnostics[0].span.unwrap().start_line, 6);
    let scene = r.scene.unwrap();
    assert_eq!(scene.blocks.len(), 3);
    let BlockKind::Styled { children, .. } = &scene.blocks[1].kind else {
        panic!()
    };
    assert_eq!(plain(paragraph(&children[0])), "one\ntwo");
    let BlockKind::Styled {
        children: inner, ..
    } = &children[1].kind
    else {
        panic!()
    };
    assert_eq!(plain(paragraph(&inner[0])), "third fourth");
    assert_eq!(plain(paragraph(&children[2])), "five\nsix");
}

#[test]
fn directives_have_typed_defaults_and_multiline_spans() {
    let scene = valid(
        r#"start
[note]
  [image
   src="assets/images/a.png" alt="The \"view\" [x]"
   caption="a\\b" /]
[/note]
[pagebreak/]
[image src="assets/images/b.jpg" layout="fullpage" alt="" /]
end"#,
    );
    assert_eq!(scene.blocks.len(), 5);
    let BlockKind::Styled { children, .. } = &scene.blocks[1].kind else {
        panic!()
    };
    let img = &children[0];
    assert_eq!(
        (
            img.span.start_line,
            img.span.start_column,
            img.span.end_line
        ),
        (3, 3, 5)
    );
    let BlockKind::Image(image) = &img.kind else {
        panic!()
    };
    assert_eq!(image.alt, r#"The "view" [x]"#);
    assert_eq!(
        image.layout,
        Layout::Inline {
            width: "100%".into(),
            caption: Some("a\\b".into())
        }
    );
    assert!(matches!(scene.blocks[2].kind, BlockKind::PageBreak));
    assert!(matches!(
        scene.blocks[3].kind,
        BlockKind::Image(Image {
            layout: Layout::FullPage { crop: Crop::Center },
            ..
        })
    ));
}

#[test]
fn malformed_syntax_never_returns_a_partial_scene() {
    for (input, code) in [
        ("[s]a[radio-2]b[/s][/radio-2]", "E0204"),
        ("[verse]\n[note]\nx\n[/verse]", "E0204"),
        ("[s]a\n\nb[/s]", "E0203"),
        ("[s]a\n[note]\nb\n[/note]\n[/s]", "E0203"),
        ("[s]a", "E0203"),
        ("[note]\na", "E0203"),
        ("[/s]", "E0204"),
        ("[s] [/s]", "E0205"),
        ("[note]\n  \n[/note]", "E0205"),
        ("[s /]", "E0205"),
        ("[s a=\"b\"]", "E0205"),
        ("a[note]", "E0205"),
        ("[note]text", "E0205"),
        ("[s", "E0205"),
        ("]", "E0205"),
        ("\\", "E0205"),
        ("\\a", "E0205"),
        ("[unknown]", "E0202"),
        ("[X]", "E0205"),
        ("[_bad]", "E0205"),
        ("[pagebreak x=\"1\" /]", "E0205"),
        ("[pagebreak /]text", "E0205"),
        ("[verse]\n[pagebreak /]\n[/verse]", "E0205"),
        (
            "[note]\n[image src=\"assets/images/a\" alt=\"\" layout=\"fullpage\"/]\n[/note]",
            "E0205",
        ),
    ] {
        let r = parse_str(input);
        assert!(r.scene.is_none(), "{input}");
        assert_eq!(r.diagnostics.last().unwrap().code, code, "{input}");
    }
}

#[test]
fn malformed_attributes_and_paths() {
    for attrs in [
        r#"alt="""#,
        r#"src="assets/images/a""#,
        r#"src="a" alt="""#,
        r#"src="assets/images/../a" alt="""#,
        r#"src="assets/images/a" alt="" alt="""#,
        r#"src="assets/images/a"alt="""#,
        r#"src="assets/images/a" alt="\n""#,
        r#"src="assets/images/a" alt="" crop="top""#,
        r#"src="assets/images/a" alt="" width="0%""#,
        r#"src="assets/images/a" alt="" width="101%""#,
        r#"src="assets/images/a" alt="" width="80""#,
        r#"src="assets/images/a" alt="" layout="fullpage" caption="no""#,
        r#"src="assets/images/a" alt="" layout="fullpage" width="50%""#,
        r#"src="assets/images/a" alt="" layout="fullpage" crop="none""#,
        r#"src="assets/images/a" alt="" other="x""#,
        r#"src="assets/images/a" alt="broken"#,
        "src=\"assets/images/a\" alt=\"one\ntwo\"",
    ] {
        let r = parse_str(&format!("[image {attrs} /]"));
        assert!(r.scene.is_none(), "{attrs}");
        assert_eq!(r.diagnostics[0].code, "E0205");
    }
}

#[test]
fn bad_input_bytes_and_controls() {
    for input in [
        &b"\xef\xbb\xbftext"[..],
        b"bad\rreturn",
        b"bad\0character",
        b"\x1f",
        b"\xc3\xa9\r\n\xff",
    ] {
        let r = parse("a.txt", input, &registry());
        assert!(r.scene.is_none());
        assert_eq!(r.diagnostics[0].code, "E0201");
        assert!(r.diagnostics[0].span.is_some());
    }
    assert_eq!(parse_str(" \t\n\r\n").diagnostics[0].code, "W0101");
}

#[test]
fn nesting_limit_reports_a_diagnostic() {
    let input = format!("{}x{}", "[s]".repeat(257), "[/s]".repeat(257));
    let r = parse_str(&input);
    assert!(r.scene.is_none());
    assert_eq!(r.diagnostics[0].code, "E0205");
}

#[test]
fn image_width_is_exact_and_crop_is_typed() {
    let scene = valid(
        r#"[image src="assets/images/a.png" alt="" width="72.50%"/]
[image layout="fullpage" src="assets/images/b.png" alt="" crop="right"/]"#,
    );
    assert!(
        matches!(&scene.blocks[0].kind,BlockKind::Image(Image{layout:Layout::Inline{width,..},..}) if width=="72.50%")
    );
    assert!(matches!(
        &scene.blocks[1].kind,
        BlockKind::Image(Image {
            layout: Layout::FullPage { crop: Crop::Right },
            ..
        })
    ));
    for width in ["0.99%", "100.001%", "1e1%", "1.2.3%"] {
        assert!(
            parse_str(&format!(
                r#"[image src="assets/images/a" alt="" width="{width}"/]"#
            ))
            .scene
            .is_none()
        );
    }
}
