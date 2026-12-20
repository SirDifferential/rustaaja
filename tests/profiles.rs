use novel::project::profile::{NumberFormat, Profile, Registry};
use serde_json::{Value, json};

fn registry() -> Registry {
    serde_json::from_value(json!({"tags":{"emphasis":{"kind":"inline"},"verse":{"kind":"block","whitespace":"preserve-lines"}}})).unwrap()
}

fn profile(data: Value) -> Result<Profile, String> {
    let mut profile: Profile = serde_json::from_value(data).map_err(|e| e.to_string())?;
    profile.resolve(&registry())?;
    Ok(profile)
}

#[test]
fn profiles_apply_target_defaults() {
    let odt = profile(json!({"target":"odt"})).unwrap();
    assert_eq!(odt.frontmatter.title_page, Some(false));
    assert_eq!(odt.body.font_size.as_deref(), Some("12pt"));
    assert_eq!(odt.page.unwrap().height.as_deref(), Some("297mm"));
    let epub = profile(
        json!({"target":"epub","publication":{"isbn":"978-0 00000000-2"},"styles":{"emphasis":{}}}),
    )
    .unwrap();
    assert_eq!(epub.publication.isbn.as_deref(), Some("9780000000002"));
    assert_eq!(
        epub.headings.chapter_number_format,
        Some(NumberFormat::Decimal)
    );
    assert_eq!(epub.frontmatter.title_page, Some(true));
    assert_eq!(epub.body.font_size, None);
    assert_eq!(epub.epub.unwrap().max_content_bytes.unwrap().get(), 250000);
}

#[test]
fn profile_rejects_foreign_or_invalid_properties() {
    for data in [
        json!({"target":"epub","headers":{}}),
        json!({"target":"epub","body":{"justify":false}}),
        json!({"target":"epub","epub":{"max_content_bytes":0}}),
        json!({"target":"odt","publication":{"isbn":"9780000000001"}}),
        json!({"target":"odt","body":{"line_height":"0em"}}),
        json!({"target":"odt","body":{"font_size":12}}),
        json!({"target":"odt","unknown":true}),
        json!({"target":"pdf"}),
        json!({"target":"epub","styles":{"missing":{}}}),
        json!({"target":"epub","styles":{"verse":{"font_size":"11pt"}}}),
        json!({"target":"epub","styles":{"verse":{"baseline":"super"}}}),
        json!({"target":"epub","styles":{"emphasis":{"margin_left":"2em"}}}),
        json!({"target":"odt","styles":{"emphasis":{"font":"missing"}}}),
        json!({"target":"odt","styles":{"verse":{"color":"#12zz00"}}}),
        json!({"target":"odt","page":{"width":"1in"},"margins":{"left":"12.7mm","right":"36pt"}}),
    ] {
        assert!(profile(data.clone()).is_err(), "{data}");
    }
}

#[test]
fn registry_rejects_reserved_or_incompatible_tags() {
    for data in [
        json!({"tags":{"image":{"kind":"block"}}}),
        json!({"tags":{"Bad":{"kind":"inline"}}}),
        json!({"tags":{"italic":{"kind":"inline","whitespace":"preserve-lines"}}}),
    ] {
        assert!(
            serde_json::from_value::<Registry>(data)
                .unwrap()
                .validate()
                .is_err()
        );
    }
    registry().validate().unwrap();
}
