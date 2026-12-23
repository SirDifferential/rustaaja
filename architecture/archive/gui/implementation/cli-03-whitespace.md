# CLI-03 whitespace-only inline styles

The author accepted [CLI-02](cli-02-image-overrides.md) and approved [CLI-03](../../tasks/gui/CLI_03_WHITESPACE.md). This completes the compiler changes for [G19](../../../gui/TESTING.md) on top of `667da0cbfedef0c23c4d80b279f3cecc04bd36c9`. The author accepted this milestone.

The [markup contract](../../../cli/MARKUP_LANGUAGE.md) now specifies W0202. The diagnostic namespace had W0201 for a collapsed newline and no previous W0202. No schema, protocol or existing diagnostic numbers changed.

## Acceptance evidence

- [Parser tests](../../../../cli/tests/markup.rs) cover single and repeated spaces, tabs, nonbreaking and narrow nonbreaking spaces, em and ideographic spaces, mixed text, combining marks, punctuation and escapes. Each offending nested style warns once at its own opening tag. Adjacent empty tags retain E0205. Invalid boundaries retain their errors.
- ASCII whitespace that previously caused an empty-style error now warns. Unicode whitespace that previously passed silently also warns. The parser preserves existing collapse, trimming and hard-break behavior. A paragraph trimmed to nothing leaves no empty run or paragraph. Existing empty-scene warnings still apply.
- [CLI tests](../../../../cli/tests/project.rs) verify the original byte offsets and scalar columns after CRLF and multibyte text, unchanged source, disabled-scene exclusion, warning severity and counts. Ordinary validation exits 0 and strict validation exits 1 for the same warning.
- [ODT tests](../../../../cli/tests/odt.rs) verify the preserved word boundary in the exported document and that a strict build leaves the previous artifact untouched.

## Verification

Headless Ubuntu 24.04.5 LTS, Rust and Cargo 1.85.0, EPUBCheck 5.2.1, LibreOffice 24.2.7.2, Typst 0.15.1, qpdf 11.9.0 and Poppler 24.02.0. Qt 6.4.2 was available. Desktop checks were outside this CLI milestone.

All 90 Rust tests passed. Both examples passed strict validation across all profiles. The disposable Wanderers Journal 2 copy from CLI-01 produced byte-identical EPUB, ODT, PDF and ownership manifest files with unchanged build messages.

```sh
cargo fmt --all -- --check
cargo clippy --locked --offline --all-targets -- -D warnings
cargo test --locked --offline
cargo build --offline --locked
target/debug/rustaaja-cli --project examples/example-novel validate --strict --all-export-profiles
target/debug/rustaaja-cli --project examples/wanderers-journal-2 validate --strict --all-export-profiles
target/debug/rustaaja-cli --project target/cli01/demo build all >target/cli03/demo.log 2>&1
diff -q target/cli01/current.log target/cli03/demo.log
sha256sum -c target/cli01/demo.sha
git diff --check
```

Next milestone · [CLI-04 protocol suitability](cli-04-protocol.md).
