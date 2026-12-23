# Verification

## Testing dependency updates

Install the [Linux build and export dependencies](../README.md#building), Qt Test, LibreOffice Writer and `python3-uno` for `/usr/bin/python3`. Then run the [test script](../test.sh) from the repository root.

```sh
./test.sh
```

Cargo runs the Rust workspace tests against the checked-in lockfile. It can fetch missing crates. For a populated cache, use `CARGO_NET_OFFLINE=true ./test.sh`. A Rust failure stops the script before packaging. The combined build then compiles the CLI and GUI, creates the Linux archive and runs CTest, including the extracted-package test. Any failed stage returns a nonzero exit status.

The test build uses `target/tests` so it leaves the normal `target/build` cache and package alone. Set `RUSTAAJA_BUILD_DIR` to choose another build directory. Qt defaults to offscreen. Use `QT_QPA_PLATFORM=wayland ./test.sh` in a Wayland session. Extra arguments go to CMake, for example `./test.sh -DCMAKE_BUILD_TYPE=Debug` for a debug GUI.

Print tests use the [synthetic chart](../cli/tests/fixtures/proof.png) and the bundled example fonts. Keep private reference projects out of tests and distributions.

These results describe the 0.1.0 release candidate. Schema 1 and protocol 1 have not been frozen.

## Coverage

All test paths below are relative to `cli/tests/`.

| Area | Result | Evidence |
| --- | --- | --- |
| UTF-8 sources | Pass | Strict UTF-8 fixtures in markup.rs. SHA-256 snapshots of the example sources matched after builds and clean. |
| Manifest ordering | Pass | project.rs orders z before a by manifest and checks the lone-part TOC. compiler.rs checks multi-part headings and depth. |
| Chapter labels | Pass | compiler.rs global ranges and full labels, heading unit tests and epub.rs chapter 21. |
| Excluded files | Pass | project.rs excludes malformed alternate prose and diagnoses missing, linked and duplicate active files. |
| Custom tags | Pass | markup.rs nested custom tags, crossed boundaries and malformed directives. profiles.rs rejects reserved names. |
| Whitespace and Unicode | Pass | markup.rs byte, CRLF, scalar, escape and preserve-lines fixtures. PDF and Writer tests extract block characters. |
| Style inheritance | Pass | project.rs nested style restoration, profiles.rs defaults and errors, epub.rs scoped fonts and odt.rs explicit resets. |
| EPUB | Pass | Real EPUBCheck, archive ordering, nav, selected assets, cover and split XHTML tests in epub.rs. |
| ODT | Pass | ODF 1.3 schemas and odt.rs Writer edit, index update, save and reopen. One master page. |
| PDF | Pass | [Print decisions](print.md) and [PDF checks](../cli/src/pdf/verify.rs). pdf.rs verifies geometry, metadata removal, glyphs, embedding and a 42-page production-threshold fixture. |
| Images | Pass | pdf.rs tests crop, dimensions and unrounded effective resolution. EPUB preserves whole plates. Writer embeds 13 illustrations in order in the full demo. |
| Contents | Pass | compiler.rs heading inventory, epub.rs nav, Writer refresh and pdf.rs actual printed page labels. |
| Front matter | Pass | Starter profile rejection, optional EPUB ISBN, ODT front switches, dedication and measured title pages in pdf.rs and odt.rs. |
| Boundaries | Pass | compiler.rs gap rules, project.rs coalesced boundaries, odt.rs separator variants, pdf.rs illustration-only and parity checks. |
| Selections | Pass | compiler.rs exact paths, deduplication and interlude ranges. All three installed exporters ran a combined chapter selection. |
| Full validation | Pass | project.rs validates invalid unselected content and a missing unselected print face before selection. |
| CLI and NDJSON | Pass | Installed CLI ran six commands. cli.rs and integration.rs check sequencing, channel separation, counts, failures and status codes. |
| Independent projects | Pass | Disposable projects without Git metadata. Starter ignores build outputs. Full repeat builds used no incremental state. |
| Safe publication | Pass | integration.rs injected failures, lock and confinement tests, late rename unit test and identical repeated artifacts. |
| Scale | Pass | [Complexity review](README.md#complexity-review) and actual 113,523-word, 60-scene trial. No synthetic scale benchmark. |
| Typography | Pass | project.rs punctuation provenance, protected text, dialogue and rejection of deferred quote transformations. [Author decision](README.md#document-decisions). |
| Versioning | Pass | Schema constant and starter are 1. NDJSON events all carry v=1. No GUI or migration layer. |
| Reference decisions | Pass | [Document decisions](README.md#document-decisions). Ordinary synopsis part, named back matter, literal URLs and heading-before-art policy retained. |
| Source review | Pass | Reviewed the source file inventory and bundle members. Only the original synthetic fixture and [authorized public example](../examples/wanderers-journal-2/README.md) are included. No private reference files, exports, caches, intermediate directories or generated example builds. |

## Combined build verification

To run only the Qt and package suites in the normal build directory, enable testing explicitly.

```sh
./build.sh -DBUILD_TESTING=ON
QT_QPA_PLATFORM=offscreen ctest --test-dir target/build --output-on-failure
```

The bundle test unpacks the archive in a temporary directory, starts the GUI there, checks the selected CLI path and validates a new project. Run `cmake -P cmake/Exports.cmake` to repeat just the dependency report after changing PATH or ODF_SCHEMA_DIR.

## Reproduction

Ubuntu 24.04.5 x86-64, glibc 2.39, libunistring 1.1, Rust and Cargo 1.85.0, GNU sha256sum 9.4, Zip 3.0, UnZip 6.00, Java 21, EPUBCheck 5.2.1, libxml2 2.9.14, local ODF 1.3 schemas, LibreOffice Writer 24.2.7.2 with python3-uno, Typst 0.15.1, qpdf 11.9.0 and Poppler 24.02.0. No downloads. Use a fresh directory for the install.

```sh
cargo fmt --all -- --check
cargo clippy --locked --offline --all-targets -- -D warnings
cargo test --locked --offline
RUSTFLAGS="--remap-path-prefix=$PWD=." cargo install --path cli --locked --offline --root "$PWD/target/verification"
git diff --check
export PATH="$PWD/target/verification/bin:$PATH"
rustaaja-cli --version
rustaaja-cli --help
for cmd in init validate tree stats build clean; do rustaaja-cli "$cmd" --help; done
```

All 75 tests passed in the original candidate. See the [CLI-01 report](archive/gui/implementation/cli-01-enabled.md) for updated coverage. The commands below use the current executable name. The installed binary was exercised with `--format ndjson` on disposable projects. Each operation was checked for contiguous sequence numbers, matching phases, diagnostic counts, terminal status and reported files. From an empty working directory after adding the installed CLI to PATH, reproduce with the following commands. The two marked validation failures are expected.

```sh
rustaaja-cli --format ndjson init new
cd new
rustaaja-cli --format ndjson validate --strict  # empty scene, exit 1
printf 'A single sentence.\\n' > manuscript/part-one/chapter-one/scene-one.txt
rustaaja-cli --format ndjson validate --export-profile epub --strict
rustaaja-cli --format ndjson validate --all-export-profiles  # incomplete paperback, exit 1
rustaaja-cli --format ndjson build epub --strict
rustaaja-cli --format ndjson build odt --strict
rustaaja-cli --format ndjson clean
```

From separate disposable copies of both example directories without build outputs, run the common commands first.

```sh
rustaaja-cli --format ndjson validate --all-export-profiles --strict
rustaaja-cli --format ndjson tree
rustaaja-cli --format ndjson stats --by-chapter
```

Small fixture only, 149 words and an intentional exclusion.

```sh
for fmt in epub odt; do
  rustaaja-cli --format ndjson build "$fmt" --strict
  rustaaja-cli --format ndjson build "$fmt" --chapters 1-2
done
rustaaja-cli --format ndjson build pdf  # low-resolution fixture, exit 1
rustaaja-cli --format ndjson clean
```

Full novel only, 113,523 words including dedication and back matter.

```sh
rustaaja-cli --format ndjson build all
rustaaja-cli --format ndjson build all
rustaaja-cli --format ndjson build odt --chapters 1-2
rustaaja-cli --format ndjson build all --chapters 1-3
rustaaja-cli --format ndjson clean
```

The two full runs matched byte for byte including the ownership manifest. Each produced EPUB, ODT and a 273-page PDF with one W0503 font warning and six W0504 image warnings. Both selections passed. Source hashes matched after cleanup. The earlier [opening comparison](print.md#page-openings) used the same layout.
