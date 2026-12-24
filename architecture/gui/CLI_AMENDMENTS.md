# CLI follow-up contracts

The [compatibility audit](../archive/gui/implementation/00-audit.md) records the original CLI baseline. [CLI-01](../archive/gui/implementation/cli-01-enabled.md) implements enabled flags. [CLI-02](../archive/gui/implementation/cli-02-image-overrides.md) implements profile image overrides. [CLI-03](../archive/gui/implementation/cli-03-whitespace.md) implements W0202. [CLI-04](../archive/gui/implementation/cli-04-protocol.md) retains protocol v1 and the existing commands. Preserve existing full and partial export behavior unless explicitly amended.

## CLI-GUI-01 enabled flags

Part table, chapter table (including backmatter), expanded scene inline table: optional boolean enabled=true. Legacy string scene means enabled=true. A false stored flag retains metadata, path, title, numbered and separator. Effective enabled = own flag && all ancestors enabled. Do not mutate descendant flags when parent toggled. Dedication generated matter remains profile-controlled, not new flag. Full and partial numbering computed from effective active chapters in original manifest order, disabled chapter does not increment; single effective active part title suppression; disabled parts not TOC; disabled backmatter omitted. All active scene/content assets validated even if partial excludes scene. Disabled sources not parsed or included in stats, TOC, exports or selection. Still validate registered structural path existence, duplicates and schema for disabled entries; no enabled scene under invalid hierarchy. Empty disabled containers permitted; effective active chapter requires at least one enabled scene; effective active part requires at least one active chapter, no renderable active manuscript => export error. Missing registered files error even disabled. Explicit selection of disabled path error (not silently include). Scene separator between effective adjacent active scene leaves only with existing rules. Report disabled separately from unregistered, informational not strict warnings. Tree events expose stored enabled and effective_enabled booleans; retain disabled nodes/order/path. If original NDJSON contract incompatible use approved additive event/fields, update docs/tests. The GUI groups ordinary project-root paths under **Other files**. The CLI ignores these files and GUI metadata.

Acceptance: default legacy input same output, false at each level, nested stored flag retained when parent reenabled, disabled malformed content ignored, missing disabled path error, empty active vs inactive, numbering/TOC/partial selectors/stats, unregistered still info, NDJSON tree states. No file mutation.

## CLI-GUI-02 profile image overrides

In each export profile add optional table:
```toml
[image_overrides]
"assets/images/city-original.png" = "assets/images/city-ebook.jpg"
```
Key/value canonical project-relative supported image asset paths under assets/images. Verify original source exists and correct image type in project validation; selected export profile validates explicit mappings (keys and values confined and existing, valid type; duplicate TOML keys error). One-step substitution only for scene image directives (including dedication/backmatter if allowed): no chains, recursive aliasing, globs or fallback on missing configured target. Existing src path remains canonical; layout, crop, width, caption, alt unchanged. Source reference validity checked for all active scenes; validation of target-specific quality, dimensions/print DPI and actual packaging uses resolved replacement, including images for unselected active source per selected-profile checks. If no map entry use original. Only resolved assets referenced by selected output embedded; no accidental packaging of original high-res asset. Override applies to scene images only, cover and separator already specified directly per export profile; do not auto-override fonts. No automatic resize, compression, grayscale, content variants or conditional scenes. Record original + resolved path in diagnostic when helpful, no raw CSS. GUI preview follows same one-step mapping; UI profile TOML remains main definition.

Acceptance: different target/profile variants same scene, no override unchanged, invalid mapping missing fails without fallback, original exists required, selected profile isolated, correct artifact uses chosen file and excludes unused original, actual print resolution measured from replacement. Regression for all three backends, no giant files required.

## CLI-GUI-03 whitespace-only inline style warning

The CLI emits `W0202` once per [whitespace-only inline style](../cli/MARKUP_LANGUAGE.md) at its opening tag. Empty pairs remain E0205. Strict validation fails on the warning. Disabled scenes are skipped. The future GUI should reject applying a new style to a whitespace-only selection.

## CLI-GUI-04 audit NDJSON and process behavior

Use the [client contract](CLI_CLIENT.md) and [v1 replay fixtures](../cli/NDJSON_PROTOCOL.md#synthetic-replay-streams). The audit found the existing commands sufficient. Whole validation at the current saved revision is the only basis for green status. The GUI owns revision tracking, stream checks, Linux process group cancellation and argument-size handling.
