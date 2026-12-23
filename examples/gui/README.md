# Illustrative GUI contracts
Theme and stats files here are examples, not manuscript export profiles. Copy into actual GUI-config locations only during implementation/testing. Stats value illustrates 142h37m. The following `structure.toml` example keeps a draft scene and an interlude registered. All three files must exist. Only `opening.txt` contributes to the book. Run `rustaaja-cli --format ndjson tree` to see the stored and inherited settings.

```toml
[[parts]]
directory = "part-one"
title = "Part One"
[[parts.chapters]]
directory = "arrival"
scenes = ["opening.txt", {file = "alternate.txt", enabled = false}]
[[parts.chapters]]
directory = "interlude"
title = "Interlude"
enabled = false
scenes = ["transmission.txt"]
```

For a scene with `src="assets/images/city-original.png"`, add this [image override](../../architecture/cli/STYLE_SYSTEM.md#image-overrides) to the EPUB profile.

```toml
[image_overrides]
"assets/images/city-original.png" = "assets/images/city-ebook.jpg"
```

Supply both physical files before validating the profile. The ODT and PDF profiles continue to use the original unless they define their own mappings.
