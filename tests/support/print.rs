use crate::support::Temp;
use std::fs;
pub fn print_fixture() -> Temp {
    const PROFILE: &str = "export-profiles/paperback.toml";
    const HOME: &str = "manuscript/part-two/return/home.txt";
    fn change(t: &Temp, path: &str, old: &str, new: &str) {
        let text = fs::read_to_string(t.0.join(path)).unwrap();
        assert!(text.contains(old));
        t.write(path, &text.replace(old, new));
    }

    let t = Temp::example();
    fs::copy(
        "docs/implementation/01-proof/proof.png",
        t.0.join("assets/images/lantern.png"),
    )
    .unwrap();
    change(
        &t,
        "manuscript/part-one/arrival/illustration.txt",
        "crop=\"top\"",
        "crop=\"right\"",
    );
    change(
        &t,
        "manuscript/part-one/arrival/encounter.txt",
        "70%",
        "85%",
    );
    change(
        &t,
        PROFILE,
        "[styles.epigraph]",
        "[styles.epigraph]\nfont='mono'",
    );
    change(
        &t,
        PROFILE,
        "spacing_after = \"1em\"\nitalic = true",
        "spacing_after = \"1em\"\nitalic = false\n[fonts.mono]\nfile='assets/fonts/DejaVuSansMono.ttf'",
    );
    let mut body = fs::read_to_string(t.0.join(HOME)).unwrap();
    for i in 1..=23 {
        body.push_str(&format!("\n\n[pagebreak /]\n\nThe night watch {i}.\n"))
    }
    t.write(HOME, &body);
    t
}
