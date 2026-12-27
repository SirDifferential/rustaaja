# PR-04 — Live spelling acceptance

**Requires** PR-03. This completes the independent spelling feature.

- [x] Compare baseline and enabled builds on the same hardware. Measure median and p95 input-to-paint latency, highlight delay, cold dictionary load, memory and cache growth. Exercise sustained typing, large pastes, scrolling and rapid scene changes in a representative 15,000-word scene.
- [x] Test slow lookups, worker failure, rapid dictionary changes, Unicode and repeated invalid words. Verify the editor never waits for a lookup and ordinary typing does not rescan the whole book. Investigate noticeable regressions before acceptance.
- [x] Run GUI tests offscreen and under headless Wayland. Check all themes and document real desktop or IME checks still needed.
- [x] Verify bundled or system dictionary discovery in a clean Linux installation. Compare builds of the same book with and without learned words and verify no spelling diagnostics enter compiler output.
- [x] Publish user instructions, dependency notices and a test report. Record measured performance and remaining limitations.

## Performance report

The median key-to-paint cost increased by **0.21 ms** in this test. The 95th percentile increased by 0.30 ms. The editor accepted input during a blocked lookup. No timing threshold is enforced in CI.

| Operation | Baseline median / p95 (ms) | Live median / p95 (ms) |
| --- | ---: | ---: |
| Key to completed viewport paint | 1.57 / 1.68 | 1.78 / 1.98 |
| Word-ending space to available underline | — | 150.41 / 161.71 |
| Scroll to paint | 0.58 / 0.62 | 0.59 / 0.64 |
| Scene switch to paint | 13.70 / 14.40 | 13.89 / 14.57 |
| Paste 2,000 words to paint | 15.67 / 16.95 | 15.86 / 16.69 |

The [benchmark](../../../gui/tests/spelling_benchmark.cpp) ran three alternating pairs of fresh processes. The table gives the median of each run's nearest-rank statistics. With five paste samples and ten highlight samples per run, their p95 is the run maximum. Qt paint completion excludes physical display latency. Highlight timing polls for a decoration every millisecond and includes the 150 ms debounce.

- Hardware and software were an Intel i7-12700, an eight-CPU quota, 6 GiB container limit, Ubuntu 24.04, GCC 13.3, Qt 6.4.2, CMake 3.28.3, Ninja Release, offscreen, 900 × 600, DejaVu Serif 14 pt. Both builds used the same benchmark source and CMake test target. Baseline was an isolated archive of `b30af6b`, before Hunspell. Live was `f68d910` with the benchmark. A follow-up run after extracting the worker into its own header measured 1.78 / 2.05 ms for typing.
- Each process used two in-memory scenes of 500 paragraphs × 30 words with inline styles, Unicode, contractions and repeated misspellings. It sent ten bursts of 21 keys, scrolled 50 times, switched scenes 20 times and pasted five times with undo. The live editor initially marked 48 visible or nearby occurrences. The benchmark exercises the editor with the default dictionary and no project word list. The [editor tests](../../../gui/tests/semantic.cpp) exercise project filtering separately.
- Median peak resident memory after opening was 46.25 MiB baseline and 53.38 MiB live. Final peaks were 63.89 and 71.70 MiB. These are process high-water marks. First English lookup including discovery and load took a median 27.34 ms across five new processes, range 27.15–27.57 ms. OS filesystem caches were left intact.
- The [worker test](../../../gui/tests/dictionary.cpp) retained two verdicts across 2,000 repeats of a valid and invalid pair. With 12,000 additional distinct invalid words, cache size plateaued at 8,192. An evicted word was rechecked with the new display offset. The initial test data accidentally repeated one key and was corrected to use a distinct prefix.
- The editor submits projected paragraphs around the viewport only. The scroll tests verify distant misspellings enter and leave the result set. At most one job per editor runs while a new request coalesces. A blocked worker test edits and switches scenes before releasing the pool. Repeated dictionary changes, a corrupt word list and recovery after refresh all passed. A missing or unreadable dictionary produces no verdicts.

## Compatibility and deployment

- All 11 suites passed with `QT_QPA_PLATFORM=offscreen ctest --test-dir target/pr02 -j2 --output-on-failure`, under X11 with Xvfb, and under Wayland using Weston 13.0.0 nested in Xvfb. The nested run used a private runtime directory and socket, the X11 backend, pixman renderer, desktop shell and `QT_QPA_PLATFORM=wayland`. This provides a virtual input seat and clipboard.
- The stock seatless `with-headless-wayland` kiosk compositor crashed during the full suite. Isolated runs also exposed the absent system clipboard. The literal paste case passed with `RUSTAAJA_TEST_NO_SEAT=1`. All 11 spelling cases passed together under the stock wrapper at 1× and 1.5×. The theme test sampled rendered red pixels under plain and styled words in Green, Amber, Light and Dark. Real desktop checks still needed include physical mixed-DPI displays, keyboard layouts, real IME composition and clipboard exchange with another application.
- With an empty home, cleared environment and `XDG_DATA_DIRS=/usr/share`, the dictionary test discovered Ubuntu's `hunspell-en-us` 1:2020.12.07-2 through Hunspell 1.7.2. The [launcher smoke test](../../../cmake/test-bundle.sh) passed on a manually staged archive of the Release GUI and existing debug CLI. This used the rebuilt Linux sandbox with system packages, without a separate clean OS installation. See [dependencies](../../../README.md#linux), [notices](../../../THIRD_PARTY_NOTICES.txt) and [user instructions](../../../gui/README.md#spelling).
- Installed `rustaaja-cli` 0.1.0 ran `validate` and `build all` on a disposable copy of the public example, first without GUI files and then with a learned word and an explicit English dictionary identifier. Separate output directories had identical SHA-256 digests for each corresponding PDF, ODT and EPUB. Both command logs matched byte for byte. The only warnings concerned the unembedded ODT font and six low-resolution print images. EPUBCheck, qpdf, ODT ZIP integrity and the ODF 1.3 content schema check passed.
- Clang-format 18, `git diff --check` and `cargo fmt --all -- --check` passed. Offline `cargo test --workspace --locked` and Clippy stopped at the missing locked `toml_writer` package. No software was downloaded. A fresh combined build remains unverified. No Rust code or inference features changed.
