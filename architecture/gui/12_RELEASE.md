# GUI-12 — First GUI release

Follow the [Semantic Versioning policy](../README.md#release-versioning). Verify that the [CLI manifest](../../cli/Cargo.toml), [root build](../../CMakeLists.txt), [GUI build](../../gui/CMakeLists.txt) and both packaged executables’ `--version` output agree on the release version.

Prerequisite 11 accepted. Audit G01–G20 with evidence, CLI version compatibility and supported schema/protocol policy, CMake/Linux installation and required runtime tools, theme fallback/Wayland caveats, safe project edits/backup responsibility, no Git commands/import, no spellchecker/conditional prose. Provide docs, build packaging per author decision, dependency licenses, About info and release notes; no proprietary font or private manuscript bundled. User approves final release; avoid unnecessary schema versions/compat layers. Stop on unresolved acceptance gap, no claim of print/EPUB reader fidelity from preview.

## 0.1.0 release review

The author approved Rustaaja 0.1.0 for Linux x86-64 on 2026-12-23. This completes GUI-12. The approved binaries identify source revision `3ad47c6ff841`. Commit `43a70039bf4e` records the packaging checks, notices and documentation with unchanged application sources.

The approved archive is `rustaaja-0.1.0-linux-x86_64.tar.gz`. Its verified SHA-256 digest is `374e02cb13057e153b6eee831c8af8dca4ea8823a432ea473cc14ab562c66c42`.

The [release notes](../../RELEASE_NOTES.md) cover installation, dependencies, editing safety and limitations. The [desktop guide](../../gui/README.md) and [hotkeys](../../docs/HOTKEYS.md) describe the editor. The [README](../../README.md#export-dependencies) gives the export tool versions and installation commands.

### Package and compatibility

- The CLI manifest, both CMake projects, packaged GUI, packaged CLI and release notes agree on 0.1.0. The [bundle test](../../cmake/test-bundle.sh) runs both version commands after extraction. It launches from outside the application directory, checks the selected CLI, creates a book in a path containing spaces and validates it.
- Support the matched pair with schema 1 and [NDJSON v1](../cli/NDJSON_PROTOCOL.md). The [client](CLI_CLIENT.md) checks tree capabilities and validates event streams. An incompatible compiler cannot safely drive project edits. No migration or cross-version guarantee is introduced.
- The eight archive entries are the launcher, two binaries, desktop entry, icon, release notes, [MIT license](../../LICENSE) and [dependency notices](../../THIRD_PARTY_NOTICES.txt). No example content, fonts, development files or export engines are shipped. Shared library resolution was checked on the build host. Review notices against `cargo metadata --locked --offline --format-version 1 --filter-platform x86_64-unknown-linux-gnu` and installed system packages on dependency changes.
- The About dialog provides author, website, license, AI disclosure, application version, source revision, OS, Qt and toml++ information. Only the build can query Git for a revision. The application offers no Git operations, import, spellchecking or conditional prose.

### Acceptance evidence

The [G01–G20 matrix](TESTING.md) and [individual GUI-11 results](../archive/gui/implementation/11-integration.md#acceptance-audit) record the scope and prior manual probes. The following checks apply to this package.

| IDs | Evidence |
| --- | --- |
| G01–G02 | [Window tests](../../gui/tests/window.cpp) cover About, themes, independent windows, activation requests and ownership. Virtual Wayland outputs used scales 1 and 2. X11 used 1.5. |
| G03–G05 | [Browser](../../gui/tests/browser.cpp) and [structure](../../gui/tests/structure.cpp) covered repair mode, registration round trips, visual names, flags, collisions, path confinement and rollback. Crash recovery and structural undo remain outside scope. |
| G06–G10 | [Editing](../../gui/tests/editing.cpp) and [semantic](../../gui/tests/semantic.cpp) covered preservation, styles, Unicode, Enter, clipboard, history, atomic saves, external conflicts and failed close. |
| G11–G13 | [Search](../../gui/tests/search.cpp) and [tools](../../gui/tests/tools.cpp) covered whole-project undo invalidation, stale previews, style changes, image directives and preview. Print and EPUB appearance require separate review. |
| G14–G15 | [Client](../../gui/tests/client.cpp) and [build](../../gui/tests/build.cpp) covered malformed streams, cancellation, selection, stale diagnostics and delivery. The extracted CLI exported the public example and a separate chapter 6 EPUB. |
| G16–G18 | Semantic, structure and editing suites checked CLI word counts, selection, signed session changes, timer checkpoints, failed writes and reopening. |
| G19 | [Rust tests](../../cli/tests) covered disabled content, image overrides, fitted plates, whitespace warnings and strict validation. |
| G20 | The public novel and long-scene regressions passed. The [earlier measurements and estimates](../archive/gui/implementation/11-integration.md#memory-and-larger-books) cover 500,000 words and 1.5 million across buffers. These are planning estimates. |

### Verification

Ubuntu 24.04 x86-64, GCC 13.3, CMake 3.28.3, Qt 6.4.2, toml++ 3.4.0, Rust 1.85.0. A disposable source tree included the public example. Repeat from the repository root with cached Rust dependencies and the [test prerequisites](../verification.md).

```sh
CARGO_NET_OFFLINE=true ./build.sh -DBUILD_TESTING=ON
QT_QPA_PLATFORM=offscreen ctest --test-dir target/build --output-on-failure
QT_QPA_PLATFORM=wayland ctest --test-dir target/build --output-on-failure
QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=1.5 xvfb-run -a -s '-screen 0 1920x1400x24' ctest --test-dir target/build --output-on-failure
cargo fmt --all -- --check
cargo clippy --locked --offline --all-targets -- -D warnings
cargo test --locked --offline --no-fail-fast
```

The archive build supplied `-DRUSTAAJA_REVISION=3ad47c6ff841` because its source copy had no Git metadata. The Wayland command ran inside a seated Weston 13 desktop using the [GUI-11 virtual display setup](../archive/gui/implementation/11-integration.md#virtual-desktop-results). Each session passed 11/11 targets, including the offscreen bundle and version checks. All 97 Rust tests and formatting and lint checks passed.

From the extracted directory, run the following against a disposable copy of the illustrated example.

```sh
./rustaaja/bin/rustaaja-cli --project "$BOOK" build all
./rustaaja/bin/rustaaja-cli --project "$BOOK" build epub --chapters 6
```

Both commands passed. The full export reported six expected low-resolution warnings and one ODT font warning. Verification used Typst 0.15.1, qpdf 11.9.0, Poppler 24.02.0, EPUBCheck 5.2.1 and ODF 1.3 schemas. Physical monitor transitions, personal IME, desktop activation, native chooser and reader appearance remain desktop review items. Automated checks cannot certify print-provider acceptance.
