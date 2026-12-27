# PR-06 — Optional advanced proofreading CLI

**Requires** PR-05 and approval of the proposed interfaces. Implement and verify the following work in order. Follow the [design](../../PROOFREADING.md) for all pass definitions and operating limits.

## PR-06a — Invocation, scope and source locations

- [ ] Implement explicit single-pass and whole-manuscript requests. Keep inference out of startup, live spelling, validation and builds. Load only user-configured local runtime and model paths.
- [ ] Inventory saved manuscript text, including disabled and unregistered files. Implement the approved scope selectors. Show planned coverage and record unreadable or malformed inputs individually.
- [ ] Re-read each scene before every pass and repeat. Map visible prose to original UTF-8 spans. Use the model tokenizer, reserve prompt and output space, and split into numbered target sentences with bounded neighboring context. Split oversized targets without silent truncation.
- [ ] Test Unicode, hidden markup, repeated phrases at distinct offsets, missing files, mid-run changes and long sentences.

## PR-06b — Independent checks

Create a separate selectable pass and positive and negative tests for each [catalogue entry](../../PROOFREADING.md#check-catalogue).

- [ ] `repeated-article`
- [ ] `repeated-word`
- [ ] `split-article`
- [ ] `conflicting-verbs`
- [ ] `missing-be`
- [ ] `missing-predicate`
- [ ] `missing-modifier`
- [ ] `missing-possessive-determiner`
- [ ] `missing-possessive-mark`
- [ ] `possessive-style`
- [ ] `missing-word`
- [ ] `incomplete-sentence`
- [ ] `redundant-preposition`
- [ ] `preposition-choice`
- [ ] `agreement`
- [ ] `tense`
- [ ] `punctuation`

Use deterministic candidate detection where appropriate. Apply the author’s possessive convention and keep valid alternatives out of definite errors. Require results for every target, allowing zero or multiple findings. Reject unsupported anchors, malformed replies, missing IDs and incomplete responses. Test a worker that stops after the first defect and one that invents issues on clean text.

## PR-06c — Overnight scheduling and verification

- [ ] Implement explicit overnight mode with preflight controls, a throughput estimate, deadline and reserved verification time. Interleave scenes and prioritize mandatory coverage before repeats.
- [ ] Run scout, independent second reader and verifier sequentially with one resident model and fresh request contexts. Keep the first reader’s findings hidden from the second. Include apparently clean passages in repeat sampling.
- [ ] Bound retries, subdivisions and optional sweeps. Track new verified findings per repeat and stop low-yield repetition. Run periodic independent clean and known-error controls.
- [ ] Merge duplicates by revision, scene, location and underlying issue. Keep distinct occurrences and independent defects. Require exact evidence and separate uncertain verdicts. Test duplicate reports across chunks, categories and readers.

## PR-06d — Recovery and morning report

- [ ] Atomically checkpoint validated results and attempts outside the book. Lock each run, support cancellation, resume and independent status inspection. Recheck fingerprints to prevent stale results. Limit requeues for changing files.
- [ ] Supervise the owned process. Detect stalls, crashes, malformed replies and memory exhaustion. Retry within finite per-unit and global budgets. Reduce batch or context, reduce offload or use CPU when allowed. Quarantine isolated failures. Persist completed work and stop with a resumable error if recovery fails.
- [ ] Produce a human-readable morning report and the approved machine-readable output. Include source anchors, category, evidence, uncertainty, elapsed time, coverage by scene and check, retries, fallback, omissions and remaining work. Distinguish complete, partial and failed runs.
- [ ] Test forced worker and supervisor termination, restart, timeout, out-of-memory simulation, full disk, deadline expiry and stale source. Verify completed units survive, retries remain bounded and incomplete coverage never reports a clean run.
- [ ] Run a representative overnight trial where hardware permits. Record quality, throughput, recovery and resource use. Document unattended invocation, optional user-service supervision, resume and private report cleanup.
