# CLI-02 profile image overrides

The author approved [CLI-01](cli-01-enabled.md) and work on [CLI-02](../../tasks/gui/CLI_02_IMAGE_OVERRIDES.md). This implements the image portion of [G19](../../../gui/TESTING.md) on top of `8c93bb5f9a2a6c96e164587183a122d762139626`. The author accepted this milestone.

[Profile syntax and examples](../../../cli/STYLE_SYSTEM.md#image-overrides) describe the optional table. Schema 1 and NDJSON 1 remain in use. Older CLI builds reject the new table. The GUI should use the same one-step lookup for previews when implemented.

## Acceptance evidence

| Check | Result |
| --- | --- |
| Profile isolation and confinement | [Project tests](../../../../cli/tests/project.rs) cover unused mappings, invalid types, missing files, duplicate keys, links, traversal, self-maps, cycles, chains and a shared destination. An invalid profile leaves other profiles usable. Active originals remain mandatory. |
| Scene semantics | Dedication, narrative and back matter resolve the same source. Width, caption, alt text and layout are preserved. Cover and separator keep their direct paths. Disabled placements do not contribute PPI checks. |
| Physical output | [Integration tests](../../../../cli/tests/integration.rs) build all three targets from the same source. The EPUB and ODT archives each contain exactly one image matching the chosen file's bytes. The PDF matches a reference PDF built directly with the print chart, including the cropped plate. An excerpt without artwork contains no images. |
| Failure and immutability | The source snapshot is unchanged. Removing the EPUB replacement fails the batch with E0303 and preserves every previously published file. |
| Print quality | [PDF tests](../../../../cli/tests/pdf.rs) reject a 149.6 ppi cropped replacement at a 150 ppi minimum even outside the excerpt. At a 100 ppi minimum, the plate and in-flow placement each warn once. Strict mode blocks publication. Unmapped images retain export-time placement checks. |
| Legacy projects | Both public projects pass strict validation of all profiles. The full Wanderers Journal 2 build matches the prior EPUB, ODT, PDF and ownership manifest hashes. Its expected W0503 and six W0504 messages are unchanged. |

## Verification

Ubuntu 24.04.5 LTS headless, Rust and Cargo 1.85.0, Typst 0.15.1, qpdf 11.9.0, Poppler 24.02.0, EPUBCheck 5.2.1 and LibreOffice 24.2.7.2. Qt 6.4.2 was available. Desktop tests were outside this CLI milestone.

The following checks passed, including 85 Rust tests with zero ignored. The demo comparison used the disposable copy and reference hashes prepared during CLI-01.

```sh
cargo fmt --all -- --check
cargo clippy --offline --locked --all-targets -- -D warnings
cargo test --locked --offline
cargo build --offline --locked
target/debug/rustaaja-cli --project examples/example-novel validate --all-export-profiles --strict
target/debug/rustaaja-cli --project examples/wanderers-journal-2 validate --all-export-profiles --strict
target/debug/rustaaja-cli --project target/cli01/demo build all >target/cli02/demo.log 2>&1
diff -q target/cli01/current.log target/cli02/demo.log
sha256sum -c target/cli01/demo.sha
git diff --check
```

Next milestone · [CLI-03 whitespace diagnostics](cli-03-whitespace.md).
