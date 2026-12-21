# Task 10 — First release review

**Candidate only.** Task 09 was accepted after the author reviewed the [page openings](09a-example.md#page-opening-review). All 24 requirements passed the checks below within their stated scope. Approval of the release, schema 1 and protocol 1 is pending. The executable remains `novel 0.1.0`. No version change, migration, tag or external publication.

## Installation and defaults

See [Linux installation](../../README.md#linux-installation). Help now explains selectors, profile names, strict handling and output location. The PDF test uses the example’s identical licensed font files instead of a container-specific directory. The source review bundle includes tests, both examples and the two synthetic Task 01 proof PDFs. The executable review bundle includes installation instructions and dependency notices. These are local review materials. No software distribution license has been chosen for the compiler in the repository. The example’s CC BY grant covers that example's text and images only.

- The [starter](../../src/project/templates/book.toml) uses schema 1, an empty scene and an incomplete paperback profile. A missing print ISBN or font blocks that profile. A freshly populated starter builds EPUB and ODT without custom fonts.
- [Style defaults](../STYLE_SYSTEM.md) and [profile tests](../../tests/profiles.rs) agree on decimal numbering, rule separators, optional transformations disabled, EPUB reader typography, ODT A4 with 25 mm margins and 12 pt double spacing, and the 300 ppi PDF minimum. The full novel overrides ODT layout and print resolution. It retains a synthetic test ISBN during review.
- [Approved print settings](01-feasibility.md#approved-decision) use a 6.14 × 9.21 inch facing trim, asymmetric bleed, 11 pt EB Garamond with 1.2 em line height, recto parts, next-page chapters, alternating headers, centered folios and Roman preliminaries. The [paperback template](../../src/project/templates/paperback.toml) requires supplied faces.
- [NDJSON v1](../NDJSON_PROTOCOL.md) and [CLI](../CLI_SPECIFICATION.md) retain separate process status and diagnostic severity. Help and version are human output. Missing or unknown commands use a null command. Exclusions emit both records and count once. Clients must check the final event and process status. Exit 5 is reserved for internal errors.

## Acceptance matrix

All test paths below are relative to `tests/`. Earlier milestone reports provide the measurements and author decisions behind the checks.

| ID | Result | Evidence |
| --- | --- | --- |
| R01 | Pass | Strict UTF-8 fixtures in markup.rs. SHA-256 snapshots of the example sources matched after builds and clean. |
| R02 | Pass | project.rs orders z before a by manifest and checks the lone-part TOC. compiler.rs checks multi-part headings and depth. |
| R03 | Pass | compiler.rs global ranges and full labels, heading unit tests and epub.rs chapter 21. |
| R04 | Pass | project.rs excludes malformed alternate prose and diagnoses missing, linked and duplicate active files. |
| R05 | Pass | markup.rs nested custom tags, crossed boundaries and malformed directives. profiles.rs rejects reserved names. |
| R06 | Pass | markup.rs byte, CRLF, scalar, escape and preserve-lines fixtures. PDF and Writer tests extract block characters. |
| R07 | Pass | project.rs nested style restoration, profiles.rs defaults and errors, epub.rs scoped fonts and odt.rs explicit resets. |
| R08 | Pass | Real EPUBCheck, archive ordering, nav, selected assets, cover and split XHTML tests in epub.rs. |
| R09 | Pass | ODF 1.3 schemas and odt.rs Writer edit, index update, save and reopen. One master page. |
| R10 | Pass | [Feasibility](01-feasibility.md) and [PDF checks](08-pdf.md). pdf.rs verifies geometry, metadata removal, glyphs, embedding and a 42-page production-threshold fixture. |
| R11 | Pass | pdf.rs tests crop, dimensions and unrounded effective resolution. EPUB preserves whole plates. Writer embeds 13 illustrations in order in the full demo. |
| R12 | Pass | compiler.rs heading inventory, epub.rs nav, Writer refresh and pdf.rs actual printed page labels. |
| R13 | Pass | Starter profile rejection, optional EPUB ISBN, ODT front switches, dedication and measured title pages in pdf.rs and odt.rs. |
| R14 | Pass | compiler.rs gap rules, project.rs coalesced boundaries, odt.rs separator variants, pdf.rs illustration-only and parity checks. |
| R15 | Pass | compiler.rs exact paths, deduplication and interlude ranges. All three installed exporters ran a combined chapter selection. |
| R16 | Pass | project.rs validates invalid unselected content and a missing unselected print face before selection. |
| R17 | Pass | Installed CLI ran six commands. cli.rs and integration.rs check sequencing, channel separation, counts, failures and status codes. |
| R18 | Pass | Disposable projects without Git metadata. Starter ignores build outputs. Full repeat builds used no incremental state. |
| R19 | Pass | integration.rs injected failures, lock and confinement tests, late rename unit test and identical repeated artifacts. |
| R20 | Pass | [Complexity review](09-integration.md#complexity-review) and actual 113,523-word, 60-scene trial. No synthetic scale benchmark. |
| R21 | Pass | project.rs punctuation provenance, protected text, dialogue and rejection of deferred quote transformations. [Author decision](05-compilation.md). |
| R22 | Pass | Schema constant and starter are 1. NDJSON events all carry v=1. No GUI or migration layer. |
| R23 | Pass | [Approved findings](00-findings.md#author-decisions) precede implementation. Ordinary synopsis part, named back matter, literal URLs and heading-before-art policy retained. |
| R24 | Pass | Reviewed the source file inventory and bundle members. Only the original synthetic fixture and [authorized public example](../../examples/wanderers-journal-2/README.md) are included. No private reference files, exports, caches, intermediate directories or generated example builds. |

## Reproduction

Ubuntu 24.04.5 x86-64, glibc 2.39, libunistring 1.1, Rust and Cargo 1.85.0, GNU sha256sum 9.4, Zip 3.0, UnZip 6.00, Java 21, EPUBCheck 5.2.1, libxml2 2.9.14, local ODF 1.3 schemas, LibreOffice Writer 24.2.7.2 with python3-uno, Typst 0.15.1, qpdf 11.9.0 and Poppler 24.02.0. No downloads. Use a fresh directory for the install.

```sh
cargo fmt --all -- --check
cargo clippy --locked --offline --all-targets -- -D warnings
cargo test --locked --offline
RUSTFLAGS="--remap-path-prefix=$PWD=." cargo install --path . --locked --offline --root "$PWD/target/10/rc"
git diff --check
export PATH="$PWD/target/10/rc/bin:$PATH"
novel --version
novel --help
for cmd in init validate tree stats build clean; do novel "$cmd" --help; done
```

All 75 tests passed. The installed binary was exercised with `--format ndjson` on disposable projects. Each operation was checked for contiguous sequence numbers, matching phases, diagnostic counts, terminal status and reported files. From an empty working directory after adding the installed CLI to PATH, reproduce with the following commands. The two marked validation failures are expected.

```sh
novel --format ndjson init new
cd new
novel --format ndjson validate --strict  # empty scene, exit 1
printf 'A single sentence.\\n' > manuscript/part-one/chapter-one/scene-one.txt
novel --format ndjson validate --export-profile epub --strict
novel --format ndjson validate --all-export-profiles  # incomplete paperback, exit 1
novel --format ndjson build epub --strict
novel --format ndjson build odt --strict
novel --format ndjson clean
```

From separate disposable copies of both example directories without build outputs, run the common commands first.

```sh
novel --format ndjson validate --all-export-profiles --strict
novel --format ndjson tree
novel --format ndjson stats --by-chapter
```

Small fixture only, 149 words and an intentional exclusion.

```sh
for fmt in epub odt; do
  novel --format ndjson build "$fmt" --strict
  novel --format ndjson build "$fmt" --chapters 1-2
done
novel --format ndjson build pdf  # low-resolution fixture, exit 1
novel --format ndjson clean
```

Full novel only, 113,523 words including dedication and back matter.

```sh
novel --format ndjson build all
novel --format ndjson build all
novel --format ndjson build odt --chapters 1-2
novel --format ndjson build all --chapters 1-3
novel --format ndjson clean
```

The two full runs matched byte for byte including the ownership manifest. Each produced EPUB, ODT and a 273-page PDF with one W0503 font warning and six W0504 image warnings. Both selections passed. Source hashes matched after cleanup. The earlier [opening comparison](09a-example.md#page-opening-review) used the same layout.

## Limits and approval

- Reader software can override EPUB layout and font choices. Writer pagination depends on installed fonts and index refresh. No cross-reader certification.
- The demo uses compact art and a test ISBN. Replace them before production and restore the 300 ppi threshold. No provider upload, physical proof, PDF/X or CMYK certification. Review crop and gutter after repagination.
- Opt-in dash and ellipsis handling preserve protected runs. Smart quotes and apostrophes return E0306 when enabled. Use literal Unicode punctuation. See [deferred features](../FUTURE_WORK.md).
- The compiler keeps the book in memory and guards style nesting at 256. The 500k-word, 50k-word chapter and 100-scene chapter figures are design targets. No performance guarantee. Publication is atomic per file. See [recovery](09-integration.md#recovery).
- Approval is required before freezing the two v1 contracts or declaring a stable release. Review package selection and the demo identifier with the author. No remote release is authorized.
