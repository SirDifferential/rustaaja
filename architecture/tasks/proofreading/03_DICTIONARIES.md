# PR-03 — Project words and proofreading options

**Requires** PR-02.

- [x] Right-click a flagged word to offer **Ignore word**, **Learn word** and **Learn name** above the ordinary editing actions. Show the clicked form on **Learn word** and the base name on **Learn name** using the same rules as dictionary insertion. Never show suggested replacements.
- [x] Ignore matching occurrences for this project until its window closes. Add learned words only to the project’s sorted, deduplicated UTF-8 `.rustaaja-gui/dictionary.txt`, one entry per line. Allow authors to version this file. Leave system dictionaries untouched.
- [x] Add **File → Options → Proofreading** for the current project. Include dictionary selection and browsing, searchable learned words, add, remove selected and clear temporary ignores. Persist portable dictionary identifiers in `.rustaaja-gui/proofreading.toml` and custom paths in local preferences.
- [x] Define matching for case, curly apostrophes and possessives. Preserve original spelling for display. Invalidate affected cached results immediately on changes. Use safe atomic writes and detect concurrent changes.

## Acceptance

- [x] Verify ignores expire on reopen, learned words survive restarts, removal restores flags, and two projects with different dictionaries remain independent.
- [x] Test read-only projects, failed saves, cancelled options and missing custom dictionaries. Verify the default build and CLI exports work without project dictionary files.

## Implementation record

Each project window owns a dictionary and a set of temporary ignores. The editor filters cached Hunspell results against these sets. Changing the selected dictionary replaces the worker and invalidates earlier replies. A missing dictionary produces no spelling verdicts and the Options page explains how to restore it.

The sorted UTF-8 word list uses case-folded NFC keys with straight and curly apostrophes treated alike. Display and storage retain the first spelling entered. **Learn word** stores a single form. **Learn name** strips one final straight or curly apostrophe, optionally followed by *s* or *S*, before validating the base. It saves the base and generates a straight-apostrophe possessive in the same write unless the base ends in *s*. Hyphens and trailing apostrophes are boundaries in the editor. This keeps the dictionary editable as one form per line without inferring which existing entries are names. Temporary ignores still cover possessives. Project words follow the same 100 UTF-16 unit limit as the live checker.

The optional TOML field `dictionary` defaults to `en_US`. Only the dictionary basename travels with the book. The custom affix path is keyed by project root in QSettings. Options stages changes until accepted. Project writes use the existing file identity and content checks, with rollback if the second write fails. Refreshing rereads both files and retains temporary ignores. The CLI and system dictionaries are unchanged.

## Verification

### Navigation and learning forms

The context menu label checks in `semantic-test spellingActions` passed under X11 and headless Wayland. All 13 offscreen suites passed after sharing the form selection logic between menu labels and dictionary insertion. Standardizing apostrophes in the example dictionary preserved all 90 lookup keys in order. `rustaaja-cli --project examples/wanderers-journal-2 validate` (0.1.0) returned identical results before and after the edit.

After adding possessive input to **Learn name**, all 13 suites passed with `QT_QPA_PLATFORM=offscreen ctest --test-dir target/pr05/root-OFF --output-on-failure`. The dictionary cases cover suffix removal, internal apostrophes, first spelling retention and reopening. The editor cases `semantic-test spellingActions spellingOptions` passed under X11 and headless Wayland. Clang-format 18 on the changed C++ files and `git diff --check` passed.

With Qt 6.4.2, Hunspell 1.7.2 and CMake 3.28.3, `CARGO_NET_OFFLINE=true ./test.sh -DRUSTAAJA_LOCAL_PROOFREADING=OFF` passed 106 Rust tests and all 13 Qt and package suites. The focused editor cases also passed under `QT_QPA_PLATFORM=xcb xvfb-run -a`. The dictionary and semantic suites passed again after adding undo checks. Clang-format 18 on changed files, `cargo fmt --all -- --check`, offline workspace Clippy with warnings denied and `git diff --check` passed. No model or manual desktop run was needed for these GUI changes.

### Initial dictionary implementation

- Ubuntu 24.04, GCC 13.3, Qt 6.4.2, Hunspell 1.7.2, CMake 3.28.3. Built with `cmake --build target/pr02 -j3`. All 11 suites passed with `QT_QPA_PLATFORM=offscreen ctest --test-dir target/pr02 -j2 --output-on-failure` and under `QT_QPA_PLATFORM=xcb xvfb-run -a`. All nine spelling cases in `semantic-test` passed under `with-headless-wayland`. Full Wayland and real desktop testing remain outside this run following the compositor failures recorded in PR-02.
- The dictionary and editor tests cover persistence, isolation, lookup matching, clicks away from the selection, failed writes and rollback, stale and read-only files, missing custom pairs, cancelled changes and live removal.
- On a disposable copy of the public example without `.rustaaja-gui`, installed `rustaaja-cli` 0.1.0 passed `validate` and `build all` without creating that directory. EPUBCheck, qpdf, ODT ZIP integrity and ODF 1.3 content schema checks passed. Expected warnings covered the unembedded ODT font and six low-resolution print images.
- Clang-format 18 on changed code, `git diff --check` and `cargo fmt --all -- --check` passed. Offline Cargo tests and Clippy remain blocked by missing locked dependency `toml_writer`. The GUI tests used the existing debug CLI.
