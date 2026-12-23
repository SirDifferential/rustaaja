# CLI-01 enabled entries

The author approved [GUI-00](00-audit.md) and the executable rename. This change implements the enabled-entry portion of [G19](../../../gui/TESTING.md) on top of `8e44949f5050454b299d9cf38c53b7d042563131`. The author approved this milestone.

Cargo installs a single executable, `rustaaja-cli 0.1.0`. The library and package retain the internal name `novel`. Previous output ownership files remain usable. Project schema 1 and protocol 1 are unchanged in version. Older strict readers reject the new key. Check both [tree fields](../../../cli/NDJSON_PROTOCOL.md) before writing [enabled settings](../../../cli/PROJECT_FORMAT.md#structuretoml).

## Acceptance evidence

| Check | Result |
| --- | --- |
| Legacy and explicit defaults | Identical EPUB, ODT, PDF and ownership manifest after making true settings explicit and adding a disabled draft referencing missing art. Source snapshot unchanged. |
| Inheritance and tree | All registered entries retain order and stored settings. Re-enabling a part restores the enabled descendants and leaves its disabled scene off. Disabled unnamed chapters show their directory in the tree and have a null number. |
| Diagnostics | One I0102 per explicit false setting, including under a disabled parent. Unregistered paths retain I0101 and exclusion events. Strict validation succeeds. Inventory counts include disabled nodes. |
| Structural validation | Missing files, links, duplicate paths, invalid names and invalid types fail. Empty disabled containers pass. Active containers require active children. |
| Content | Disabled malformed markup, invalid UTF-8, empty prose and image separator requirements are skipped. Enabling invalid prose fails even outside a partial selection. |
| Compilation | Active numbering, ranges, statistics, part suppression, back matter omission and separator adjacency pass. Mixed and inherited disabled selections fail with E0401. All parts disabled gives zero narrative words and E0305 on export even with active back matter. |

## Verification

Ubuntu 24.04.5 LTS, headless, Rust and Cargo 1.85.0, Typst 0.15.1, qpdf 11.9.0, LibreOffice 24.2.7.2 and EPUBCheck 5.2.1. Qt 6.4.2 was available. No desktop code changed, so Qt, X11 and Wayland tests were outside this milestone.

The following checks passed, including 80 Rust tests with zero ignored. The [project tests](../../../../cli/tests/project.rs) cover the state transitions and [integration tests](../../../../cli/tests/integration.rs) exercise published artifacts.

```sh
cargo fmt --all -- --check
cargo clippy --locked --offline --all-targets -- -D warnings
cargo test --locked --offline
cargo metadata --offline --locked --no-deps --format-version 1
cargo install --locked --offline --path . --root "$PWD/target/cli01/install"
target/cli01/install/bin/rustaaja-cli --version
target/cli01/install/bin/rustaaja-cli --project examples/example-novel validate --all-export-profiles --strict
git diff --check
```

On a disposable copy of Wanderers Journal 2, the pre-change binary and the new binary produced identical SHA-256 hashes for all three artifacts and the ownership manifest. Both runs retained the expected one W0503 and six W0504 warnings. This comparison used the public example's normal build settings.

```sh
target/cli01/old --project target/cli01/demo build all
sha256sum target/cli01/demo/build/{epub.epub,odt.odt,paperback.pdf,.novel-outputs.json} >target/cli01/demo.sha
cargo build --locked --offline
target/debug/rustaaja-cli --project target/cli01/demo build all
sha256sum -c target/cli01/demo.sha
```

Next milestone · [CLI-02 image overrides](cli-02-image-overrides.md).
