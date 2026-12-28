# PR-08 — Deterministic proofreading in the Rust CLI

**Future task after PR-07.** Reuse the Rust checks and source mapping from [PR-06](06_PROOFREAD_CLI.md). Make the deterministic checks available on explicit request in ordinary CLI builds without llama.cpp, a model or a GPU. Agree on the public invocation and report format before implementation.

## Checks

- [ ] Detect adjacent duplicate articles and words. Distinguish likely mistakes from valid repetitions such as “had had”, emphasis and stuttering. Mark ambiguous cases for review.
- [ ] Check possessives of names ending in s against the configured house style. Handle straight and curly apostrophes and avoid imposing a convention when none is set.
- [ ] Detect accidental repeated punctuation such as doubled commas. Allow ellipses and deliberate punctuation sequences.
- [ ] Check quotation balance across paragraphs. Account for continued dialogue, nested quotations and apostrophes. Report uncertain boundaries for review.

## Source verification and acceptance

- [ ] Map findings in visible prose to the original file, line, column and UTF-8 span. Exclude markup syntax and attributes. Deduplicate by revision, location and issue while preserving identical phrases at distinct positions.
- [ ] In the optional model workflow, resolve exact quotes within their sentence IDs locally. Test a unique quote with an incorrect occurrence number, repeated and fabricated quotes, stale revisions and mixed valid and invalid findings. Keep valid findings and reject ambiguous matches. A location match alone does not establish a grammar error.
- [ ] Add positive and negative fixtures for each rule. Verify deterministic output in both build configurations without starting a model. Confirm that proofreading leaves source bytes, validation and exports unchanged.
- [ ] Measure inference calls avoided and coverage retained against the [second CPU trial](05_LOCAL_INFERENCE.md#second-cpu-trial-with-five-larger-models). Keep contextual checks for issues that exact scans cannot reliably identify.
