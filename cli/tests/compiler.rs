use novel::{
    compiler::{Content, Front, Kind, ResolvedDocument, Selection, Source},
    project::{
        Project,
        profile::{SeparatorKind, Start},
    },
};
use std::path::Path;

fn compile(name: &str, selection: Selection) -> ResolvedDocument {
    let p = Project::load(Path::new("../examples/example-novel")).unwrap();
    Source::read(&p).unwrap().compile(name, &selection).unwrap()
}
fn labels(doc: &ResolvedDocument) -> Vec<&str> {
    doc.toc.iter().map(|t| t.label.as_str()).collect()
}
fn numbers(list: &str) -> Selection {
    Selection::Numbers(list.parse().unwrap())
}

#[test]
fn full_navigation_and_opening_art() {
    let doc = compile("epub", Selection::Full);
    assert_eq!(
        doc.front,
        [
            Front::Cover("assets/images/lantern.png".into()),
            Front::Title,
            Front::Copyright,
            Front::Dedication,
            Front::Contents
        ]
    );
    assert!(doc.dedication.is_some());
    assert_eq!(
        labels(&doc),
        [
            "Foreword",
            "A Note from the Archivist",
            "Part One — The Signal",
            "Chapter One",
            "Interlude",
            "Chapter Two — The Crossing",
            "Part Two — The Light",
            "Chapter Three",
            "The Lantern Song"
        ]
    );
    assert_eq!(
        doc.toc.iter().map(|e| e.depth).collect::<Vec<_>>(),
        [0, 1, 0, 1, 1, 1, 0, 1, 0]
    );
    assert_eq!(doc.sections.last().unwrap().kind, Kind::Backmatter);
    let mut ids = std::collections::HashSet::new();
    for (heading, section) in doc.toc.iter().zip(&doc.sections) {
        assert_eq!(*heading, section.heading);
        assert!(heading.id.starts_with("n-") && ids.insert(&heading.id));
    }
    let arrival = &doc.sections[3].scenes;
    assert_eq!(arrival.len(), 3);
    assert_eq!(arrival[0].separator_after, None);
    assert!(matches!(arrival[0].blocks[0].content, Content::Image(_)));
    assert!(arrival[0].blocks[0].break_before && arrival[1].blocks[0].break_before);
    assert_eq!(arrival[1].separator_after, Some(SeparatorKind::Rule));
    assert_eq!(arrival[2].separator_after, None);
    assert!(!doc.assets.contains("assets/images/separator.png"));
    let pdf = compile("paperback", Selection::Full);
    assert_eq!(pdf.front[0], Front::HalfTitle);
    assert_eq!(pdf.sections[0].start, Start::Recto);
    assert_eq!(pdf.sections[1].start, Start::NextPage);
}

#[test]
fn global_ranges_and_original_labels() {
    let doc = compile("epub", numbers("3,1-2,2,1-3"));
    assert_eq!(
        labels(&doc),
        [
            "Chapter One",
            "Interlude",
            "Chapter Two — The Crossing",
            "Chapter Three"
        ]
    );
    assert!(doc.partial && doc.front.is_empty() && doc.dedication.is_none());
    assert!(doc.toc.iter().all(|e| e.depth == 0));
    let single = compile("epub", numbers("2"));
    assert_eq!(single.toc, [doc.toc[2].clone()]);
    assert_eq!(single.sections[0].number, Some(2));
    assert!(single.assets.is_empty());
    assert_eq!(
        labels(&compile("odt", numbers("2,1"))),
        ["Chapter 1", "Chapter 2 — The Crossing"]
    );
}

#[test]
fn exact_paths_order_gaps_and_deduplication() {
    let paths = |files: &[&str]| {
        Selection::Scenes(
            files
                .iter()
                .map(|f| format!("manuscript/part-one/arrival/{f}.txt"))
                .collect(),
        )
    };
    let doc = compile("epub", paths(&["encounter", "illustration", "encounter"]));
    assert_eq!(labels(&doc), ["Chapter One"]);
    let scenes = &doc.sections[0].scenes;
    assert_eq!(scenes.len(), 2);
    assert!(scenes[0].path.ends_with("illustration.txt"));
    assert_eq!(scenes[0].separator_after, Some(SeparatorKind::Rule));
    assert_eq!(scenes[1].separator_after, None);
    assert!(!doc.assets.contains("assets/fonts/DejaVuSansMono.ttf"));
    let art = compile("epub", paths(&["illustration"]));
    assert_eq!(art.toc, doc.toc);
    assert!(art.sections[0].scenes[0].blocks[0].break_before);
    let named = compile(
        "epub",
        Selection::Chapters(vec!["manuscript/part-one/interlude".into()]),
    );
    assert_eq!(labels(&named), ["Interlude"]);
    let parts = compile(
        "epub",
        Selection::Parts(vec![
            "manuscript/part-two".into(),
            "manuscript/foreword".into(),
        ]),
    );
    assert_eq!(
        labels(&parts),
        ["A Note from the Archivist", "Chapter Three"]
    );
}
