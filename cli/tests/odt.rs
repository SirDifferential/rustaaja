//! Exercise ODF validation and Writer using only disposable synthetic projects.
mod support;
use std::{fs, process::Command};
use support::{Temp, read, xpath};
const TARGET: &str = "odt";
const PREFIX: &str = "";
const PROFILE: &str = "export-profiles/odt.toml";
const FRONT: &str = "\n[frontmatter]\nhalf_title=true\ntitle_page=true\ncopyright=true\ndedication=true\ntable_of_contents=true\n";

fn with_front() -> Temp {
    let t = Temp::example();
    let profile = fs::read_to_string(t.0.join(PROFILE)).unwrap();
    t.write(PROFILE, &(profile + FRONT));
    t
}

#[test]
fn centered_openers_use_paragraph_margins_and_editable_title_text() {
    let t = with_front();
    t.write(
        "manuscript/part-two/return/home.txt",
        "[epigraph]\nSentinel\n[/epigraph]\n",
    );
    let file = t.build(&["--strict"]);
    let xml = read(&file, "content.xml");
    let styles = read(&file, "styles.xml");
    assert_eq!(xml.matches(">The Lantern Archive</text:p>").count(), 2);
    assert_eq!(styles.matches("fo:text-transform=\"uppercase\"").count(), 2);
    assert_eq!(xml.matches(">Dedication</text:p>").count(), 1);
    assert_eq!(styles.matches("<style:master-page ").count(), 1);
    for role in [
        "HalfTitle",
        "Title",
        "Subtitle",
        "Author",
        "Publication",
        "Dedication",
        "ContentsTitle",
        "Part",
        "Chapter",
    ] {
        let query = format!(
            "count(//*[starts-with(@*[local-name()='name'],'{role}')]/*[@*[local-name()='text-align']='center'])"
        );
        assert_ne!(xpath(&styles, &query), "0", "{role}");
    }
    // Writer adds the epigraph's 12 pt before to the chapter's 82 pt after.
    let name = xpath(
        &xml,
        "string(//*[local-name()='h' and .='Chapter 3']/@*[local-name()='style-name'])",
    );
    assert_eq!(
        xpath(
            &styles,
            &format!(
                "string(//*[@*[local-name()='name']='{name}']/*/@*[local-name()='margin-bottom'])"
            )
        ),
        "82pt"
    );
}

#[test]
fn editable_outline_images_styles_and_repeatability() {
    let t = Temp::example();
    let file = t.build(&["--strict"]);
    let bytes = fs::read(&file).unwrap();
    assert_eq!(bytes, fs::read(t.build(&[])).unwrap());
    assert_eq!(&bytes[30..38], b"mimetype");
    assert_eq!(bytes[8..10], [0, 0]);
    assert_eq!(bytes[28..30], [0, 0]);
    assert_eq!(&bytes[38..77], b"application/vnd.oasis.opendocument.text");
    let xml = read(&file, "content.xml");
    let styles = read(&file, "styles.xml");
    assert_eq!(xpath(&xml, "count(//*[local-name()='h'])"), "9");
    assert_eq!(
        xpath(&xml, "string((//*[local-name()='h'])[6])"),
        "Chapter 2 — The Crossing"
    );
    assert!(!xml.contains("table-of-content") && !xml.contains("For those who"));
    assert!(xml.contains("▀▀▀▀ █████") && xml.contains("<text:line-break/>"));
    assert!(xml.contains("The archive's lantern symbol"));
    assert_eq!(xml.matches("text:anchor-type=\"as-char\"").count(), 2);
    assert_eq!(
        read(&file, "META-INF/manifest.xml")
            .matches("image/png")
            .count(),
        1
    );
    assert_eq!(styles.matches("<style:master-page ").count(), 1);
    assert_eq!(styles.matches("<style:page-layout ").count(), 1);
    assert!(styles.contains("fo:line-height=\"200%\"") && styles.contains("fo:border-bottom="));
    assert!(
        styles.contains("fo:page-width=\"210mm\"") && styles.contains("fo:margin-left=\"25mm\"")
    );
    assert!(styles.contains("style:rfc-language-tag=\"en-GB\""));
    let combined = xpath(
        &xml,
        "string(//*[local-name()='span' and .='only']/@*[local-name()='style-name'])",
    );
    assert!(!combined.is_empty());
    assert_eq!(
        xpath(
            &styles,
            &format!(
                "count(//*[@*[local-name()='name']='{combined}']/*[@*[local-name()='font-weight']='bold' and @*[local-name()='text-underline-style']='solid'])"
            )
        ),
        "1"
    );
    assert_eq!(
        xpath(
            &xml,
            "count(//*[local-name()='h'][.='Chapter 1']/following-sibling::*[1]//*[local-name()='image'])"
        ),
        "1"
    );
    assert_eq!(
        xpath(
            &styles,
            "count(//*[local-name()='style' and starts-with(@*[local-name()='name'],'Illustration')]/*[@*[local-name()='break-before']='page'])"
        ),
        "1"
    );
    assert!(read(&file, "meta.xml").contains("The Lantern Archive"));
}

#[test]
fn partial_omits_matter_and_keeps_numbering() {
    let t = with_front();
    let file = t.build(&["--chapters", "2"]);
    assert!(
        file.file_name()
            .unwrap()
            .to_str()
            .unwrap()
            .starts_with("odt-partial-")
    );
    let xml = read(&file, "content.xml");
    assert_eq!(xml.matches("<text:h ").count(), 1);
    assert!(xml.contains("Chapter 2 — The Crossing") && xml.contains("text:outline-level=\"1\""));
    for absent in [
        "table-of-content",
        "Foreword",
        "The Lantern Song",
        "The Lantern Archive",
        "draw:image",
    ] {
        assert!(!xml.contains(absent))
    }
    assert!(!read(&file, "styles.xml").contains("break-before"));
    let art = t.build(&["--scene", "manuscript/part-one/arrival/illustration.txt"]);
    let art_xml = read(&art, "content.xml");
    assert_eq!(art_xml.matches("<text:h ").count(), 1);
    assert_eq!(art_xml.matches("<draw:image ").count(), 1);
    assert_eq!(art_xml.matches("<text:p ").count(), 1);
    assert_ne!(file, art);
}

#[test]
fn named_font_nested_sizes_resets_and_strict_warning() {
    let t = Temp::starter(
        "[quotation]\nA[emphasis]B[strong]C[/strong]D[/emphasis]E\n[/quotation]\n\nX & <Y>.",
    );
    let file = t.build(&[]);
    let before = fs::read(&file).unwrap();
    let font = "assets/fonts/DejaVuSansMono.ttf";
    fs::copy(format!("../examples/example-novel/{font}"), t.0.join(font)).unwrap();
    t.write(
        PROFILE,
        r##"target="odt"
[body]
font="mono"
justify=true
hyphenation=true
[fonts.mono]
file="assets/fonts/DejaVuSansMono.ttf"
[styles.quotation]
font_size="1.5em"
margin_left="1em"
alignment="right"
line_height="1.2em"
[styles.emphasis]
font_size="0.5em"
italic=true
underline=true
letter_spacing="0.1em"
color="#010203"
[styles.strong]
italic=false
underline=false
strikethrough=true
baseline="super"
small_caps=true
background="#ffeeaa"
"##,
    );
    let events = t.run(&["--strict"], 1);
    assert!(
        events
            .iter()
            .any(|e| e["code"] == "W0503" && e["severity"] == "warning")
    );
    assert_eq!(fs::read(&file).unwrap(), before);
    let styles = read(&t.build(&[]), "styles.xml");
    for attr in [
        "DejaVu Sans Mono",
        "fo:font-size=\"9pt\"",
        "fo:margin-left=\"18pt\"",
        "fo:letter-spacing=\"0.9pt\"",
        "fo:font-style=\"normal\"",
        "style:text-underline-style=\"none\"",
        "style:text-position=\"super 58%\"",
        "fo:hyphenate=\"true\"",
        "fo:line-height=\"120%\"",
        "fo:text-align=\"justify\"",
        "fo:background-color=\"#ffeeaa\"",
    ] {
        assert!(styles.contains(attr), "{attr}")
    }
    assert_eq!(styles.matches("style:family=\"text\"").count(), 2);
    assert!(read(&file, "content.xml").contains("X &amp; &lt;Y&gt;"));
}

#[test]
fn separator_variants_and_missing_schema_preserve_output() {
    let t = Temp::example();
    let settings = fs::read_to_string(t.0.join(PROFILE)).unwrap();
    t.write(
        PROFILE,
        &settings.replace("kind = \"rule\"", "kind = \"image\""),
    );
    let file = t.build(&[]);
    assert_eq!(
        read(&file, "content.xml").matches("<draw:image ").count(),
        3
    );
    assert_eq!(
        read(&file, "META-INF/manifest.xml")
            .matches("image/png")
            .count(),
        2
    );
    t.write(
        PROFILE,
        &settings.replace("kind = \"rule\"", "kind = \"space\"\nspacing='1.5em'"),
    );
    let file = t.build(&[]);
    assert!(read(&file, "styles.xml").contains("fo:line-height=\"18pt\""));
    let before = fs::read(&file).unwrap();
    let out = Command::new(env!("CARGO_BIN_EXE_rustaaja-cli"))
        .current_dir(&t.0)
        .env("ODF_SCHEMA_DIR", t.0.join("missing"))
        .args(["build", "odt"])
        .output()
        .unwrap();
    assert_eq!(out.status.code(), Some(4));
    assert!(String::from_utf8_lossy(&out.stderr).contains("E0602"));
    assert_eq!(fs::read(file).unwrap(), before);
}

// python3-uno is LibreOffice's installed test bridge. The application
// itself never launches an office process or rewrites an ODT for validation.
#[test]
fn writer_updates_outline_after_edit_and_save_copy() {
    let t = with_front();
    let file = t.build(&["--strict"]);
    let before = fs::read(&file).unwrap();
    let output=Command::new("/usr/bin/python3").current_dir(&t.0).args(["-I","-c",r#"
import os, subprocess, time, uno
from pathlib import Path
from com.sun.star.beans import PropertyValue

def prop(name, value):
    p = PropertyValue()
    p.Name, p.Value = name, value
    return p

root = Path.cwd()
pipe = 'noveltest' + str(os.getpid())
proc = subprocess.Popen(['libreoffice', '-env:UserInstallation=' + (root/'profile').as_uri(),
    '--headless', '--norestore', '--nodefault', '--nofirststartwizard',
    '--accept=pipe,name=' + pipe + ';urp;StarOffice.ComponentContext'])
try:
    local = uno.getComponentContext()
    resolver = local.ServiceManager.createInstanceWithContext('com.sun.star.bridge.UnoUrlResolver', local)
    for i in range(100):
        try:
            ctx = resolver.resolve('uno:pipe,name=' + pipe + ';urp;StarOffice.ComponentContext')
            break
        except Exception:
            time.sleep(.1)
    else:
        raise RuntimeError('Writer did not start')
    desktop = ctx.ServiceManager.createInstanceWithContext('com.sun.star.frame.Desktop', ctx)
    def load(path):
        d = desktop.loadComponentFromURL(path.as_uri(), '_blank', 0,
            (prop('Hidden',True), prop('MacroExecutionMode',0), prop('UpdateDocMode',0)))
        assert d and not d.isReadonly()
        return d
    doc = load(root/'build/odt.odt')
    assert doc.DocumentIndexes.Count == 1 and doc.GraphicObjects.Count == 2
    index = doc.DocumentIndexes.getByIndex(0)
    assert 'Chapter 2 — The Crossing' in index.Anchor.String
    paragraphs = doc.Text.createEnumeration()
    headings = []
    view = doc.CurrentController.ViewCursor
    while paragraphs.hasMoreElements():
        p = paragraphs.nextElement()
        if not p.supportsService('com.sun.star.text.Paragraph'):
            continue
        if p.OutlineLevel:
            headings.append(p.String)
            if p.String == 'Interlude':
                p.String = 'Edited Interlude'
            if p.String == 'Chapter 1':
                view.gotoRange(p.Start, False)
                opener = view.Page
        if p.ParaStyleName.startswith('Illustration') and 'art' not in locals():
            view.gotoRange(p.Start, False)
            art = view.Page
        if p.String.startswith('A light remembers'):
            view.gotoRange(p.Start, False)
            prose = view.Page
    assert len(headings) == 9 and headings[-1] == 'The Lantern Song'
    assert art == opener + 1 and prose == art + 1, (opener, art, prose)
    assert 'Trust only the northern lantern.' in doc.Text.String
    assert '▀▀▀▀ █████' in doc.Text.String
    index.update()
    lines = index.Anchor.String.splitlines()
    assert len(lines) == 10 and any(line.startswith('Edited Interlude\t') for line in lines), lines
    assert all(line.split('\t')[-1].isdigit() for line in lines[1:])
    copy = root/'edited.odt'
    doc.storeToURL(copy.as_uri(), (prop('FilterName', 'writer8'),))
    doc.close(True)
    doc = load(copy)
    assert 'Edited Interlude' in doc.DocumentIndexes.getByIndex(0).Anchor.String
    assert doc.GraphicObjects.Count == 2
    doc.close(True)
    desktop.terminate()
finally:
    try:
        proc.wait(timeout=3)
    except subprocess.TimeoutExpired:
        proc.terminate()
        proc.wait(timeout=5)
"#]).output().unwrap();
    assert!(output.status.success(), "{output:?}");
    assert_eq!(fs::read(file).unwrap(), before);
}

#[test]
fn broken_staged_references_cannot_replace_the_previous_document() {
    use std::os::unix::fs::PermissionsExt;
    let t = Temp::example();
    let file = t.build(&[]);
    let before = fs::read(&file).unwrap();
    // Alter only a disposable staging member immediately before compression.
    for (change, reason) in [
        (
            "sed -i 's/text:style-name=\"Body[0-9]*\"/text:style-name=\"Missing\"/' content.xml",
            "undefined ODT paragraph style",
        ),
        (
            "sed -i 's|Pictures/image0.png|Pictures/missing.png|' content.xml",
            "picture reference",
        ),
        (
            "sed -i 's|image/png|image/jpeg|' META-INF/manifest.xml",
            "media type mismatch",
        ),
        (
            "sed -i 's@<text:line-break/>@<text:invalid/>@' content.xml",
            "schema validation",
        ),
    ] {
        t.write("zip",&format!("#!/bin/sh\nset -e\nif [ \"$3\" = -9 ]; then {change}; fi\nexec /usr/bin/zip \"$@\"\n"));
        fs::set_permissions(t.0.join("zip"), fs::Permissions::from_mode(0o700)).unwrap();
        let events = t.run(&[], 3);
        assert!(
            events
                .iter()
                .any(|e| e["code"] == "E0502" && e["message"].as_str().unwrap().contains(reason)),
            "{events:?}"
        );
        assert_eq!(fs::read(&file).unwrap(), before);
    }
}

#[test]
fn whitespace_warning_allows_export_but_strict_preserves_previous_file() {
    let t = Temp::starter("Before[emphasis]  [/emphasis]after.");
    let file = t.build(&[]);
    let xml = read(&file, "content.xml").replace("<text:s/>", " ");
    assert!(xpath(&xml, "string(//*[local-name()='body'])").contains("Before after."));
    let published = fs::read(&file).unwrap();
    t.write(
        "manuscript/part-one/chapter-one/scene-one.txt",
        "Changed[emphasis]\t[/emphasis]draft.",
    );
    let events = t.run(&["--strict"], 1);
    assert_eq!(events.iter().filter(|e| e["code"] == "W0202").count(), 1);
    assert_eq!(events.last().unwrap()["errors"], 0);
    assert_eq!(fs::read(file).unwrap(), published);
}

#[test]
fn fitted_plate_centers_the_complete_image_on_its_own_page() {
    let t = Temp::example();
    let scene = "manuscript/part-one/arrival/illustration.txt";
    t.write(
        scene,
        r#"[image src="assets/images/lantern.png" layout="fullpage-fit" width="50%" alt="Map" /]"#,
    );
    let file = t.build(&["--scene", scene]);
    let xml = read(&file, "content.xml");
    let styles = read(&file, "styles.xml");
    // The 160 × 247 mm text area leaves 63.5 mm above an 80 × 120 mm image.
    assert!(xml.contains(r#"svg:width="226.771654pt""#));
    assert!(xml.contains(r#"svg:height="340.15748pt""#));
    assert!(styles.contains(r#"fo:margin-top="180pt""#));
    assert!(styles.contains(r#"fo:break-before="page""#));
}

#[test]
fn fitted_plate_leaves_the_divider_on_the_following_text_page() {
    let t = Temp::example();
    let map = r#"[image src="assets/images/lantern.png" layout="fullpage-fit" alt="Map" /]"#;
    t.write("manuscript/part-one/arrival/opening.txt", map);
    let file = t.build(&[]);
    let styles = read(&file, "styles.xml");
    assert_eq!(
        xpath(
            &styles,
            "count(//*[starts-with(@*[local-name()='name'],'Separator')]/*[local-name()='paragraph-properties' and @*[local-name()='break-before']='page'])"
        ),
        "1"
    );
    t.write("manuscript/part-one/arrival/encounter.txt", map);
    assert!(t.run(&[], 1).iter().any(|e| e["code"] == "E0302"));
}
