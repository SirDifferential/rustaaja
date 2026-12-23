# Project format (schema 1)

Paths are relative UTF-8, case-sensitive, forward slash separated. No absolute paths, empty components, "." or "..", NUL, backslash, symlink traversal or file aliasing. Require ordinary files/directories under project boundary; reject symlinks in managed paths (including build). Unknown TOML keys/type mismatches are errors; duplicate keys rejected by TOML parser. No implicit environment substitution. Defaults below are explicit; no inheritance. TOML dates may be local dates only.

## Layout

```
book.toml
structure.toml
markup.toml
dedication.txt                 # optional scene syntax
manuscript/<part>/<chapter>/<scene>.txt
backmatter/<chapter>/<scene>.txt
assets/images/
assets/fonts/
export-profiles/<name>.toml
build/                         # generated, gitignored
.gitignore
```

Extra author research belongs outside the project. Excluded .txt files/directories inside manuscript/backmatter are allowed; report sorted project-relative paths as out-of-build, do not parse them. Unexpected nesting or non-scene files in an active chapter should be reported as informational unless they conflict with the registered hierarchy. Active paths must match exactly the levels above. Hidden editor backup files are not scene candidates unless registered as valid .txt names.

## book.toml

Root keys: schema_version (integer required, exactly 1), book (table required).
Book keys: title, author, language (nonempty strings required; language BCP 47); subtitle, publisher, edition, copyright (strings, default empty); publication_date (optional TOML local date). No segment language or localized variants. Print profile ISBN is required for build, EPUB optional, ODT optional. Require author to fill copyright/publisher/date before commercial publication; empty values omitted instead of inventing facts.

## structure.toml

Register at least one table in `parts`. The optional `backmatter` array defaults to empty. Array order controls reading order. Each part requires a single-component `directory` and a nonblank `title`. When only one part is active, its heading is omitted from the book and contents.

Parts, chapters, back matter chapters and inline scene tables accept a boolean `enabled` that defaults to true. A filename string also means enabled. To set a scene aside, use `{file = "draft.txt", enabled = false}`. An entry is active only when it and all its ancestors are enabled. Re-enabling a parent preserves each child's setting. Dedication stays under profile control.

An active part needs at least one active chapter in `chapters`. An active chapter needs at least one active scene. Inactive containers may omit their child array or leave it empty. All registered names, types, paths and duplicates are checked, including inactive files and directories. Disabled files must exist. Their contents are skipped. You can disable every part while editing. Export requires renderable narrative content.

Chapter fields:
- directory: required single component, unique within part/backmatter.
- title: optional nonblank string; no filename-derived published names.
- numbered: optional boolean. Default true if title absent, else false. False with no title is invalid. If true and title present use numbered label plus title.
- scenes: ordered array of filenames or inline tables. Each filename is a single component ending .txt. Inline table keys file (required), enabled (optional boolean), separator_after (optional string: default, none, rule, space, image). Non-default override selects separator kind with export profile's settings for that kind; an active image override requires a configured separator image. Disabled scenes leave their active neighbors adjacent. Skipping an active scene in a partial selection resets the separator to the profile default.
- For backmatter, title required and numbered absent/false only. It never advances numbering. Otherwise same chapter schema.
- No explicit IDs required. Canonical project-relative paths identify nodes. Rename changes identity. Duplicate registration and conflicting paths are errors.
- Prologues, epilogues and interludes can be ordinary named chapters anywhere. A foreword, synopsis or other introductory part uses a normal part title and at least one chapter with scenes. Use a named unnumbered chapter to preserve the first narrative number. Standard part and chapter headings, TOC and selection rules apply. Intro illustrations/epigraphs live in scenes.

```toml
[[parts]]
directory = "part-one"
title = "Part One"
[[parts.chapters]]
directory = "arrival"
scenes = [{file = "illustration.txt", separator_after = "none"}, "opening.txt"]
[[parts.chapters]]
directory = "interlude"
title = "Interlude"
scenes = ["interlude.txt"]
[[parts.chapters]]
directory = "escape"
title = "The Escape"
numbered = true
scenes = ["escape.txt"]
[[backmatter]]
directory = "music"
title = "Sheet Music"
scenes = ["song.txt"]
```

Separators appear only between scenes in the same chapter. Empty active scenes and all-empty active chapters produce warnings. Front and back matter alone cannot satisfy the narrative export requirement.

## markup.toml and export profiles

Root [tags.NAME] entries: kind = "inline" or "block" required; whitespace = "collapse" (default) or "preserve-lines" (block-only). See the [grammar](MARKUP_LANGUAGE.md) and [styles](STYLE_SYSTEM.md) for valid names/reserved tags/defaults. An export profile file is named with an ASCII slug [a-z0-9][a-z0-9_-]*; target required ("epub", "odt", "pdf"). Names epub, odt and paperback are defaults selected when --export-profile omitted. One ODT starter for editorial/critique. Multiple independently configured export profiles allowed.

The [style reference](STYLE_SYSTEM.md) and the target guides describe profile fields and defaults. Profile filename is selection key, not title/ID. No inheritance.

## Assets and validation

The manuscript always names the original image. Even when a profile supplies an [image override](STYLE_SYSTEM.md#image-overrides), project validation requires the original. Selected profile validation also checks both paths of every mapping.

Image paths start assets/images/, font paths assets/fonts/. Require existing regular files and verify supported formats from content, not extension alone. Use JPEG or PNG images and OTF or TTF fonts. External resources and SVG are unsupported. No remote URLs. Asset names in packaging use deterministic safe IDs independent of user path syntax; XML escaping and URL encoding required.
Validate all active scene content and referenced images, even for partial builds. Selected export profile validation checks styles used anywhere active, its fonts, separator and cover references; unrelated profile may be incomplete without blocking build. Standalone validate without profile checks project only; --all-export-profiles checks each. Missing registered scene is error; unregistered scenes are informational. Dedication optional file if missing; no special book-level epigraph.
