# PR-08 — Deterministic proofreading in the Rust CLI

**Moved ahead of the remaining PR-06 work by the author.** Reuse the Rust checks and source mapping from [PR-06](06_PROOFREAD_CLI.md). Make the deterministic checks available on explicit request in ordinary CLI builds without llama.cpp, a model or a GPU.

## Approved interface

Use `rustaaja-cli proofread --deterministic` in both builds. Reuse the manuscript selectors from the [local CLI](../../../docs/proofreading.md). Always check for apostrophe-only possessives of names ending in s. Keep rule-only checks independent of model configuration, workers and run directories.

Print a human summary or one versioned report on stdout with `--json`. Include coverage, source path and revision, rule ID, confidence, visible evidence, one-based line and Unicode column, and a zero-based end-exclusive UTF-8 byte range. Keep findings advisory and distinguish unreadable or stale scenes from clean scenes.

## Evaluation baseline

The second CPU trial ran two windows × two sweeps × 18 checks per model. The two adjacent-repeat checks accounted for eight of the 72 requests. Preserve checks that need context, including the wrong-word check responsible for the known line 11 candidate. Measure the grouped CLI separately because its first group also includes split articles and competing verbs.

## Findings and model boundaries

The rule scanner uses the compiler’s paragraph tree. It compares visible words case-insensitively across inline styles, folds straight and curly apostrophes for comparisons, and preserves original spelling in evidence. It treats punctuation between words as a boundary. Repeated articles and common function words are likely errors. Other repetitions, including grammatical repeats, are review candidates. The style check uses a capital letter as a name heuristic and never guesses a missing possessive. Quote state is local to a scene. A matching opener at a new paragraph continues speech. A single quote inside a word is an apostrophe.

The model screen now retains paragraph and sentence indices across windows, including split sentences. The verifier still receives the intact paragraph where possible. Accept evidence only when it matches uniquely inside the flagged sentences. An identical phrase in an unflagged sentence cannot supply evidence. The report stores zero-based sentence indices per paragraph under `targets`. Checkpoints that lack those IDs cannot resume safely. The developer probe counts fabricated and ambiguous predictions independently, so valid siblings survive a bad occurrence number.

The first-step model workflow still covers 18 checks in six groups. Keep competing verbs, separated articles, missing words, contextual possessives, unusual word choice and grammatical agreement for contextual analysis. The deterministic command gives a separate baseline. It does not silently omit those checks from model runs.

## Checks

- [x] Detect adjacent duplicate articles and words. Distinguish likely mistakes from valid repetitions such as “had had”, emphasis and stuttering. Mark ambiguous cases for review.
- [x] Check possessives of names ending in s against the apostrophe-only house style. Handle straight and curly apostrophes.
- [x] Detect accidental repeated punctuation such as doubled commas. Allow ellipses and deliberate punctuation sequences.
- [x] Check quotation balance across paragraphs. Account for continued dialogue, nested quotations and apostrophes. Report uncertain boundaries for review.

## Source verification and acceptance

- [x] Map findings in visible prose to the original file, line, column and UTF-8 span. Exclude markup syntax and attributes. Deduplicate by revision, location and issue while preserving identical phrases at distinct positions.
- [x] In the optional model workflow, resolve exact quotes within their sentence IDs locally. Test a unique quote with an incorrect occurrence number, repeated and fabricated quotes, stale revisions and mixed valid and invalid findings. Keep valid findings and reject ambiguous matches. A location match alone does not establish a grammar error.
- [x] Add positive and negative fixtures for each rule. Verify deterministic output in both build configurations without starting a model. Confirm that proofreading leaves source bytes, validation and exports unchanged.
- [x] Measure inference calls avoided and coverage retained against the [second CPU trial](05_LOCAL_INFERENCE.md#second-cpu-trial-with-five-larger-models). Keep contextual checks for issues that exact scans cannot reliably identify.

## Verification

- Ran both packaged CLIs on the saved public example with `proofread --deterministic --json`. Byte comparisons matched across builds and repeated runs. The 55 manuscript files produced eight adjacent-repeat findings and three quote-boundary findings. One repeat was classified as likely and ten findings were marked for review. No source was edited.
- Reconstructed the second CPU trial’s two original windows from the unmodified chapter 4 scene 02, split after 647 bytes with 703 bytes remaining. Both builds checked both windows with zero inference calls and zero rule findings. The likely real-word substitution on line 11 needs a contextual check. The original trial had no labelled positives for the new rules, so it cannot establish recall. The original raw CPU replies were unavailable for rescoring. Tests cover incorrect occurrence numbers, overlapping and repeated matches, invented quotes, mixed replies and stale revisions.
- In the historical per-check schedule, replacing only the two adjacent-repeat passes would remove 8 of 72 requests per model (11.1%, or 40 across five models). The remaining 64 include both wrong-word sweeps. This is a schedule comparison, not a measured runtime improvement. The current grouped sweep saves zero requests automatically because its first group also covers competing verbs and separated articles. The standalone command runs no model. No live model rerun was needed to compare rule outputs.
- The export fixture intentionally includes an unregistered malformed draft. The default scan reported partial coverage as expected. Running with `--active-only` allowed the integration test to compare the same selected text as export. It checked the source snapshot, validation events and byte-identical repeated PDF, EPUB and ODT builds.
- Rust 1.85.0, locked offline dependencies. `cargo fmt --all -- --check`, `git diff --check` and `cargo clippy --locked --offline --workspace --all-targets -- -D warnings` passed, including Clippy with `--features local-proofreading`. Ran `./test.sh -DRUSTAAJA_LOCAL_PROOFREADING=OFF` and `ON` in separate build directories. Rust passed 106 and 122 tests respectively, with two stand-in worker entry points invoked by parent tests in the enabled build. Both configurations passed all 12 Qt and packaging tests.
