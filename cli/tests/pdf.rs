//! Synthetic print interiors only. The original example deliberately lacks
//! print-resolution artwork and the required minimum page count.
#[path = "support/print.rs"]
mod print;
#[allow(dead_code)]
mod support;
use serde_json::Value;
use std::{fs, path::Path, process::Command};
use support::Temp;

const TARGET: &str = "pdf";
const PREFIX: &str = "";
const PROFILE: &str = "export-profiles/paperback.toml";
const OPENING: &str = "manuscript/part-one/arrival/opening.txt";
const HOME: &str = "manuscript/part-two/return/home.txt";
fn change(t: &Temp, path: &str, old: &str, new: &str) {
    let text = fs::read_to_string(t.0.join(path)).unwrap();
    assert!(text.contains(old));
    t.write(path, &text.replace(old, new));
}
use print::print_fixture as fixture;
fn tool(file: &Path, command: &str, args: &[&str]) -> String {
    let mut cmd = Command::new(command);
    cmd.args(args).arg(file);
    if command == "pdftotext" {
        cmd.arg("-");
    }
    let out = cmd.output().unwrap();
    assert!(out.status.success(), "{out:?}");
    String::from_utf8(out.stdout).unwrap()
}
fn pdf(file: &Path) -> Value {
    serde_json::from_str(&tool(file, "qpdf", &["--json"])).unwrap()
}
fn text(file: &Path) -> Vec<String> {
    tool(file, "pdftotext", &["-layout"])
        .split_terminator('\x0c')
        .map(|s| s.trim().to_owned())
        .collect()
}
fn page(pdf: &Value, n: usize) -> &Value {
    &pdf["qpdf"][1][format!("obj:{}", pdf["pages"][n - 1]["object"].as_str().unwrap())]["value"]
}
#[test]
fn opening_positions_are_relative_to_trim_and_include_the_epigraph_margin() {
    let t = fixture();
    change(
        &t,
        HOME,
        "The lantern still burned.",
        "[epigraph]\nSentinel\n[/epigraph]",
    );
    let file = t.build(&[]);
    let top = |page: &str, word: &str| {
        let tsv = tool(&file, "pdftotext", &["-tsv", "-f", page, "-l", page]);
        let line = tsv
            .lines()
            .find(|line| line.ends_with(&format!("\t{word}")))
            .unwrap();
        line.split('\t').nth(7).unwrap().parse::<f64>().unwrap() - 9.
    };
    // Poppler word bounds for the fixture’s DejaVu Serif and Mono fonts.
    for (page, word, expected) in [
        ("1", "THE", 188.6),
        ("2", "THE", 44.6),
        ("3", "Copyright", 368.4),
        ("4", "Dedication", 230.0),
        ("4", "For", 275.4),
        ("5", "Contents", 47.0),
        ("7", "Foreword", 242.0),
        ("18", "Chapter", 209.4),
        ("18", "Sentinel", 332.1),
    ] {
        let y = top(page, word);
        assert!(
            (y - expected).abs() < 1.,
            "{word} on page {page} starts at {y}"
        );
    }
}

#[test]
fn full_geometry_metadata_contents_crop_and_repeatability() {
    let t = fixture();
    let file = t.build(&["--strict"]);
    let before = fs::read(&file).unwrap();
    assert_eq!(before, fs::read(t.build(&["--strict"])).unwrap());
    let data = pdf(&file);
    assert_eq!(data["pages"].as_array().unwrap().len(), 42);
    assert!(data["qpdf"][1]["trailer"]["value"].get("/Info").is_none());
    assert!(!data.to_string().contains("/Metadata"));
    assert_eq!(data["qpdf"][0]["pdfversion"], "1.7");
    assert_eq!(data["pages"][5]["label"]["/S"], "/r");
    assert_eq!(data["pages"][6]["label"]["/St"], 1);
    assert_eq!(
        page(&data, 1)["/MediaBox"],
        serde_json::json!([0, 0, 451.08, 681.12])
    );
    assert_eq!(
        page(&data, 1)["/TrimBox"],
        serde_json::json!([0, 9, 442.08, 672.12])
    );
    assert_eq!(
        page(&data, 2)["/TrimBox"],
        serde_json::json!([9, 9, 451.08, 672.12])
    );
    let pages = text(&file);
    assert!(pages[2].contains("ISBN 9780000000002"));
    assert!(pages[5].is_empty() && pages[15].is_empty());
    assert_eq!(pages[6], "Foreword");
    assert!(pages[9].contains("Chapter 1") && pages[9].ends_with('4'));
    assert!(pages[10].is_empty());
    assert!(pages[11].contains("▀▀▀▀ █████") && pages[11].contains("glass—and"));
    assert!(pages[12].contains("The archive's lantern symbol"));
    assert!(pages[13].starts_with("The Lantern Archive"));
    assert!(pages[14].starts_with("Example Author"));
    assert!(pages[41].contains("The Lantern Song"));
    let nums: Vec<_> = pages[4]
        .lines()
        .filter_map(|line| line.split_whitespace().last()?.parse::<usize>().ok())
        .collect();
    assert_eq!(nums, [1, 2, 3, 4, 8, 9, 11, 12, 36]);
    let obj = data["pages"][10]["contents"][0]
        .as_str()
        .unwrap()
        .split_whitespace()
        .next()
        .unwrap();
    let stream = tool(
        &file,
        "qpdf",
        &[&format!("--show-object={obj}"), "--filtered-stream-data"],
    );
    assert!(stream.contains("544.896 0 0 681.12 -93.816 0 cm"));
    let fonts = tool(&file, "pdffonts", &[]);
    for name in [
        "DejaVuSansMono",
        "DejaVuSerif-Italic",
        "DejaVuSerif-BoldItalic",
    ] {
        assert!(fonts.contains(name))
    }
    let tsv = tool(&file, "pdftotext", &["-tsv", "-f", "12", "-l", "12"]);
    let word = |s: &str| {
        tsv.lines()
            .find(|line| line.ends_with(&format!("\t{s}")))
            .unwrap()
            .split('\t')
            .skip(6)
            .take(2)
            .map(|v| v.parse::<f64>().unwrap())
            .collect::<Vec<_>>()
    };
    let (a, b) = (word("Mara"), word("archives"));
    assert!((a[0] - b[0] - 11.).abs() < 0.02);
    assert!((b[1] - a[1] - 13.2).abs() < 0.02);
}

#[test]
fn partial_preserves_global_numbers_and_literal_typst_text() {
    let t = fixture();
    change(
        &t,
        HOME,
        "The lantern still burned.",
        r#"Literal #panic("unsafe") and #read("book.toml")."#,
    );
    change(&t, PROFILE, "{author}", "{chapter_title}");
    change(&t, PROFILE, "position = \"center\"", "position = \"outer\"");
    let file = t.build(&["--chapters", "3"]);
    assert!(
        file.file_name()
            .unwrap()
            .to_str()
            .unwrap()
            .starts_with("paperback-partial-")
    );
    let pages = text(&file);
    assert_eq!(pages.len(), 24);
    assert!(pages[0].starts_with("Chapter 3") && pages[0].ends_with('1'));
    assert!(pages[0].contains("#panic(") && pages[0].contains("#read("));
    assert!(pages.last().unwrap().ends_with("24"));
    for s in ["Contents", "ISBN", "The Lantern Song", "Foreword"] {
        assert!(!pages.join("").contains(s))
    }
    assert!(!t.0.join("build/paperback.pdf").exists());
    change(
        &t,
        PROFILE,
        "start_on = \"next-page\"",
        "start_on = \"verso\"",
    );
    let pages = text(&t.build(&["--chapters", "3"]));
    assert!(pages[0].is_empty() && pages[1].ends_with('2'));
}

#[test]
fn pagination_modes_nonfacing_and_suppressed_furniture() {
    let t = fixture();
    change(
        &t,
        PROFILE,
        "frontmatter = \"roman\"",
        "frontmatter = \"arabic\"",
    );
    change(
        &t,
        PROFILE,
        "start_on = \"next-page\"",
        "start_on = \"recto\"",
    );
    let file = t.build(&[]);
    let data = pdf(&file);
    assert_eq!(data["pages"][5]["label"]["/St"], 6);
    assert_eq!(data["pages"][6]["label"]["/St"], 1);
    assert_eq!(data["pages"][7]["label"]["/S"], "/D");
    assert!(text(&file)[7].is_empty());
    change(
        &t,
        PROFILE,
        "frontmatter = \"arabic\"",
        "frontmatter = \"continuous\"",
    );
    change(
        &t,
        PROFILE,
        "start_on = \"recto\"",
        "start_on = \"next-page\"",
    );
    change(&t, PROFILE, "facing_pages = true", "facing_pages = false");
    change(&t, PROFILE, "enabled = true", "enabled = false");
    change(&t, PROFILE, "0.125in", "0in");
    let file = t.build(&[]);
    let data = pdf(&file);
    assert_eq!(data["pages"][5]["label"]["/St"], 6);
    assert_eq!(
        page(&data, 2)["/MediaBox"],
        serde_json::json!([0, 0, 442.08, 663.12])
    );
    let pages = text(&file);
    assert_eq!(pages[5], "Foreword");
    assert!(pages[6].starts_with("A Note from the Archivist"));
}

#[test]
fn variable_font_small_caps_and_explicit_glyph_face() {
    let t = fixture();
    for suffix in ["", "-Italic"] {
        let name = format!("EBGaramond{suffix}.ttf");
        fs::copy(
            Path::new("../examples/wanderers-journal-2/assets/fonts").join(&name),
            t.0.join("assets/fonts").join(name),
        )
        .unwrap();
    }
    change(&t, PROFILE, "DejaVuSerif-BoldItalic", "EBGaramond-Italic");
    change(&t, PROFILE, "DejaVuSerif-Bold", "EBGaramond");
    change(&t, PROFILE, "DejaVuSerif", "EBGaramond");
    let events = t.run(&["--chapters", "3"], 1);
    assert!(events.iter().any(|e| e["code"] == "E0303"
        && e["file"] == OPENING
        && e["span"]["start_line"] == 7
        && e["message"].as_str().unwrap().contains("U+2580")));
    change(
        &t,
        PROFILE,
        "[styles.underline]",
        "[fonts.blocks]\nfile='assets/fonts/DejaVuSerif.ttf'\n[styles.underline]\nfont='blocks'",
    );
    change(
        &t,
        OPENING,
        "▀▀▀▀ █████",
        "[underline]▀▀▀▀ █████[/underline]",
    );
    change(
        &t,
        HOME,
        "The lantern",
        "[smallcaps]The lantern[/smallcaps]",
    );
    let file = t.build(&[]);
    let fonts = tool(&file, "pdffonts", &[]);
    assert!(
        fonts.contains("EBGaramond-Regular")
            && fonts.contains("EBGaramond-Italic")
            && fonts.contains("DejaVuSerif")
    );
}

#[test]
fn provider_and_asset_failures_leave_previous_pdf_intact() {
    let t = fixture();
    let file = t.build(&[]);
    let before = fs::read(&file).unwrap();
    change(&t, PROFILE, "0.76in", "0.25in");
    assert!(
        t.run(&[], 3)
            .iter()
            .any(|e| e["message"].as_str().is_some_and(|s| s.contains("0.375in")))
    );
    change(&t, PROFILE, "0.25in", "0.76in");
    t.write(HOME, "Short ending.");
    assert!(t.run(&[], 3).iter().any(|e| {
        e["message"]
            .as_str()
            .is_some_and(|s| s.contains("at least 24"))
    }));
    fs::copy(
        "../examples/example-novel/assets/images/lantern.png",
        t.0.join("assets/images/lantern.png"),
    )
    .unwrap();
    assert!(
        t.run(&[], 1)
            .iter()
            .any(|e| e["code"] == "E0303" && e["message"].as_str().unwrap().contains("ppi"))
    );
    fs::remove_file(t.0.join("assets/fonts/DejaVuSerif.ttf")).unwrap();
    assert!(
        t.run(&[], 1)
            .iter()
            .any(|e| e["code"] == "E0303" && e["file"] == "assets/fonts/DejaVuSerif.ttf")
    );
    assert_eq!(fs::read(file).unwrap(), before);
    assert_eq!(fs::read_dir(t.0.join("build")).unwrap().count(), 2);
}

#[test]
fn flowing_prose_keeps_the_final_sentence_before_a_forced_break() {
    let t = fixture();
    let prose = "Across the harbor, a bell rang twice and the lights went out. ".repeat(80);
    change(
        &t,
        HOME,
        "The lantern still burned.",
        &format!("{prose}\n\nThe last signal faded."),
    );
    let pages = text(&t.build(&["--chapters", "3"]));
    let end = pages
        .iter()
        .position(|p| p.contains("The last signal faded."))
        .unwrap();
    assert!(end > 0);
    assert!(pages[end + 1].contains("The night watch 1."));
    assert_eq!(pages.join(" ").matches("harbor").count(), 80);
}

#[test]
fn paperback_preserves_rgb_and_flattens_transparency_on_white() {
    let t = fixture();
    let path = "assets/images/lantern.png";
    fs::copy(
        "../examples/example-novel/assets/images/lantern.png",
        t.0.join(path),
    )
    .unwrap();
    let original = fs::read_to_string(t.0.join(PROFILE)).unwrap();
    t.write(
        PROFILE,
        &format!("{original}\n[images]\nminimum_ppi = 20\n"),
    );
    let file = t.build(&[]);
    let images = tool(&file, "pdfimages", &["-list"]);
    let rows: Vec<_> = images.lines().skip(2).collect();
    assert_eq!(rows.len(), 2, "{images}");
    for row in rows {
        assert_eq!(row.split_whitespace().nth(6), Some("3"), "{images}");
    }

    let source = include_bytes!("fixtures/transparent.png");
    fs::write(t.0.join(path), source).unwrap();
    let file = t.build(&[]);
    let images = tool(&file, "pdfimages", &["-list"]);
    let rows: Vec<_> = images.lines().skip(2).collect();
    assert_eq!(rows.len(), 2, "{images}");
    for row in rows {
        let fields: Vec<_> = row.split_whitespace().collect();
        assert_eq!(&fields[2..5], &["image", "260", "390"], "{images}");
    }
    // Read the embedded pixels. Half-opaque red should be pink on white.
    let pixels = |pdf: &Path| {
        assert!(
            Command::new("pdfimages")
                .arg(pdf)
                .arg(t.0.join("pixels"))
                .status()
                .unwrap()
                .success()
        );
        fs::read(t.0.join("pixels-000.ppm")).unwrap()
    };
    assert!(pixels(&file).ends_with(&[255, 128, 128]));
    assert_eq!(fs::read(t.0.join(path)).unwrap(), source);
    assert_eq!(fs::read(&file).unwrap(), fs::read(t.build(&[])).unwrap());

    // A black line on transparent indexed pixels uses a tRNS palette.
    fs::copy("tests/fixtures/indexed-transparency.png", t.0.join(path)).unwrap();
    let ppm = pixels(&t.build(&[]));
    let rgb = &ppm[ppm.len() - 260 * 390 * 3..];
    assert!(rgb.starts_with(&[0, 0, 0]));
    assert!(rgb.ends_with(&[255, 255, 255]));
}

#[test]
fn configured_minimum_checks_unrounded_crop_and_in_flow_resolution() {
    let t = fixture();
    let path = "assets/images/lantern.png";
    // The demo plate measures 149.6 ppi after crop. pdfimages rounds it to 150.
    fs::copy(
        "../examples/wanderers-journal-2/assets/images/plate-01.jpg",
        t.0.join(path),
    )
    .unwrap();
    let original = fs::read_to_string(t.0.join(PROFILE)).unwrap();
    let minimum = |ppi| {
        t.write(
            PROFILE,
            &format!("{original}\n[images]\nminimum_ppi = {ppi}\n"),
        )
    };
    for limit in [300, 150] {
        if limit != 300 {
            minimum(limit);
        }
        assert!(t.run(&[], 1).iter().any(|e| {
            e["code"] == "E0303"
                && e["file"] == path
                && e["message"]
                    .as_str()
                    .unwrap()
                    .contains(&format!("149.6 ppi, minimum {limit}"))
        }));
    }
    minimum(100);
    let events = t.run(&[], 0);
    let warnings: Vec<_> = events
        .iter()
        .filter(|e| e["code"] == "W0504" && e["file"] == path)
        .collect();
    assert_eq!(warnings.len(), 2);
    assert!(
        warnings[0]["message"]
            .as_str()
            .unwrap()
            .contains("full-page")
    );
    assert!(warnings[1]["message"].as_str().unwrap().contains("in-flow"));
    let file = t.0.join("build/paperback.pdf");
    let before = fs::read(&file).unwrap();
    t.write(OPENING, "Changed for strict build.");
    let strict = t.run(&["--strict"], 1);
    assert_eq!(strict.last().unwrap()["warnings"], 2);
    assert_eq!(strict.last().unwrap()["errors"], 0);
    assert_eq!(fs::read(file).unwrap(), before);
    t.write("manuscript/part-one/arrival/illustration.txt", "No plate.");
    minimum(250);
    assert!(
        t.run(&[], 1)
            .iter()
            .any(|e| e["code"] == "E0303" && e["message"].as_str().unwrap().contains("in-flow"))
    );
}

#[test]
fn image_minimum_is_a_positive_integer_for_pdf_only() {
    let t = Temp::example();
    let project = novel::project::Project::load(&t.0).unwrap();
    let profile = "export-profiles/check.toml";
    for target in ["epub", "odt"] {
        t.write(
            profile,
            &format!("target='{target}'\n[images]\nminimum_ppi=100"),
        );
        assert_eq!(project.profile("check").unwrap_err().code, "E0302");
    }
    let base = fs::read_to_string(t.0.join(PROFILE)).unwrap();
    for invalid in ["0", "-1", "1.5", "'100'", "true"] {
        t.write(profile, &format!("{base}\n[images]\nminimum_ppi={invalid}"));
        assert_eq!(project.profile("check").unwrap_err().code, "E0101");
    }
    t.write(profile, &format!("{base}\n[images]\nminimum_ppi=450"));
    assert!(project.profile("check").is_ok());
}

#[test]
fn mapped_placements_checked_before_selection_and_warn_once() {
    let t = fixture();
    let variant = "assets/images/variant.jpg";
    fs::copy(
        "../examples/wanderers-journal-2/assets/images/plate-01.jpg",
        t.0.join(variant),
    )
    .unwrap();
    let base = fs::read_to_string(t.0.join(PROFILE)).unwrap();
    let minimum = |ppi| {
        t.write(
            PROFILE,
            &format!(
                "{base}
[image_overrides]
'assets/images/lantern.png'='{variant}'
[images]
minimum_ppi={ppi}
"
            ),
        )
    };
    minimum(150);
    let failed = t.run(&["--chapters", "3"], 1);
    assert!(failed.iter().any(|e| {
        e["code"] == "E0303"
            && e["file"] == variant
            && e["message"]
                .as_str()
                .unwrap()
                .contains("149.6 ppi, minimum 150")
    }));
    assert!(!failed.iter().any(|e| e["phase"] == "export_pdf"));
    minimum(100);
    for events in [t.run(&[], 0), t.run(&["--chapters", "3", "--strict"], 1)] {
        let warnings: Vec<_> = events
            .iter()
            .filter(|e| e["code"] == "W0504" && e["file"] == variant)
            .collect();
        assert_eq!(warnings.len(), 2);
        for kind in ["full-page", "in-flow"] {
            assert!(warnings.iter().any(|e| {
                let msg = e["message"].as_str().unwrap();
                msg.contains(kind) && msg.contains("assets/images/lantern.png")
            }));
        }
        assert_eq!(events.last().unwrap()["errors"], 0);
    }
}

#[test]
fn consecutive_fitted_plates_pass_placement_checks_on_both_page_sides() {
    let t = fixture();
    t.write(
        "manuscript/part-one/arrival/illustration.txt",
        r#"[image src="assets/images/lantern.png" layout="fullpage-fit" width="75%" alt="First" /]
[image src="assets/images/lantern.png" layout="fullpage-fit" alt="Second" /]"#,
    );
    t.build(&[]);
}
