# PR-09 — Classify findings and test reverification

**PR-09 complete. Automatic filtering stays disabled.** Extends [saved run review](07_REPORT_REVIEW.md). The author accepts some false positives and considers the current volume nearly acceptable. The first question is how often an extra verifier would dismiss genuine errors the current scan already found.

**Keep every finding visible by default.** No confidence tiers, automatic suppression, reranking, training or LoRA. The experiment cannot resolve findings, edit text, or change ordinary scans, compiler validation or exports.

## PR-09a — Manual classification

Replace the generic **Resolve** action with three explicit decisions.

| Action | Meaning |
| --- | --- |
| Correct finding | The reported defect is real. This records a judgement without applying a correction. |
| False positive | The reported defect is absent. A stylistic preference alone counts here. |
| Intentional | The author recognizes the irregularity and wants to keep it. |

- [x] Keep the row in place and show its decision. Keep file and branch navigation. Allow changing a decision and **Reopen** to clear it. Advance to the next undecided occurrence without losing the list position. Keep the existing tree colours for outstanding work and coverage. Make open and total counts explicit.
- [x] Persist one decision per existing occurrence key in private `review.json`. Preserve the original report, project association, atomic writes, stale-token checks, locks, external run support and read-only restrictions. Repeated phrases and duplicate entries must remain independent.
- [x] Replace unclassified resolution in the CLI and GUI together. Keep prior resolved entries visible as previously reviewed with no known label. Never infer that they were false positives. Allow explicit classification. Confirm the review command and storage contract against the [versioning policy](../../README.md#release-versioning) before implementation.
- [x] Test persistence across restarts, changing labels, reopening, old decisions, duplicate findings, moved reports and unchanged source bytes, undo history and screening counts. Update the desktop and CLI guides.

Collect decisions on an existing overnight run before testing the verifier. Classify the original findings before editing the book where possible. Record whether the author reviewed all findings or a sample.

### PR-09a verification

The [CLI guide](../../../docs/proofreading.md#review-saved-runs) and [desktop guide](../../../gui/README.md#review-saved-proofreading-runs) document the new workflow. The [release notes](../../../RELEASE_NOTES.md) record the pre-1.0 command change. Version 2 private review state protects labels against older clients. Compiler NDJSON, project schema and the original scan remain unchanged.

- Linux, Rust 1.85.0, Qt 6.4.2, GCC 13.3. Ran `CARGO_NET_OFFLINE=true ./test.sh -DRUSTAAJA_LOCAL_PROOFREADING=ON` and `OFF` with separate build directories. Enabled passed 136 Rust tests and 14 Qt and package suites. Disabled passed 106 Rust tests and 13 suites. Two ignored Rust worker entry points run through their parent tests.
- `cargo fmt --all -- --check`, clang-format 18 checks, `git diff --check` and offline locked Clippy for all targets with warnings denied passed in both configurations.
- Qt tests verified all decisions, changes, reopening, persistence, coverage, unchanged source, undo and navigation across 1,500 rows. Xvfb and headless Weston desktop passed. The Weston kiosk compositor crashed once and passed on rerun. Physical desktop behaviour remains unverified. Synthetic reports only. No live model or author classification required for these tests.

### PR-09a follow-up — Correction pass

- [x] Keep all findings visible by default. **Correct findings only** switches the current branch and tree counts to correct findings awaiting attention. **Refresh** retains the filter.
- [x] **Resolve** marks one correct occurrence addressed. The classification remains available for evaluation. **Reopen** restores an addressed issue to the correction list. On an unaddressed review it clears the decision.
- [x] Preserve existing version 1 and 2 decisions. Write private state version 3 on first resolution. Verify the workflow with duplicate findings, a 1,500-row list and a reopened run.

The follow-up passed `CARGO_NET_OFFLINE=true ./test.sh -DRUSTAAJA_LOCAL_PROOFREADING=ON`, formatting, locked offline Clippy, and the Qt review suite on Xvfb and headless Weston desktop with the toolchain above. No live reports or model runs were needed. Physical KDE testing remains outstanding.

PR-09b includes addressed findings when the original scene revision is available. Keep the two author fields out of inference prompts.

## PR-09b — Replay findings without rescanning

CLI invocation from a book directory using [the replay guide](../../../docs/proofreading.md#compare-verifiers-on-saved-findings).

```sh
rustaaja-cli proofread --reverify RUN_ID
```

- [x] Support selecting an external `report.json` as in [PR-07](07_REPORT_REVIEW.md). Keep this operation explicit and gated by local proofreading. Do not start it from the GUI, on opening a run or during an ordinary overnight scan.
- [x] Read a stable snapshot of an idle run. Include every original finding, including classified and uncertain ones. Skip screening and candidate discovery. Reread the saved source and reconstruct the target sentence and bounded surrounding context with the original markup mapping. Verify revision, range and evidence. Record missing, changed or ambiguous inputs as skipped. Never guess a replacement location.
- [x] Send one finding per request. Keep human decisions out of prompts and model responses. Reuse local model settings, bounded context, one resident worker, timeout, retry, cancellation and checkpoint handling. No chat history between requests.
- [x] Write a separate private experiment result outside the book. Key results by original run, checkpoint digest and occurrence. Record model, prompt version, settings, elapsed time, coverage, failures and verdicts. Preserve earlier experiments for comparison. Resume only compatible work. Keep experiment results separate from the GUI run list.
- [x] Test with a controlled worker. Prove that no screening requests occur, each eligible occurrence gets a result, interruptions resume safely and a replay cannot change the manuscript, original checkpoint or human decisions.

## PR-09c — Measure the cost of rejecting findings

- [x] Use the same frozen findings for a keep-everything baseline, a generic reviewer and a reviewer with instructions specific to the reported check. Hold model, context and decoding settings constant. Start with one model. Only investigate additional models if the first results justify doing so.
- [x] Ask whether the **reported defect** has a defensible interpretation in context. Require specific evidence for dismissal. Preserve plausible errors, ambiguity and failed requests. Return a proposed dismissal or retention with a short grammatical or contextual reason. Do not search for other defects or generate replacement prose.
- [x] Include the author's perception-verb and ellipsis examples as false-positive controls, and the contextual wrong-word example as a genuine finding to retain. Include previously detected seeded errors where authorized. Separate prompt-development examples from held-out evaluation. Keep private passages and reports out of Git.
- [x] Join verdicts to manual labels only after inference. For each variant and check, report counts and denominators for genuine findings retained, genuine findings incorrectly dismissed and false positives correctly dismissed. Break out intentional usages, undecided items, skips and failures separately. Show every lost genuine finding with its original location and reason in the private comparison report. Report timing and peak memory.
- [x] Compare variants first by lost genuine findings, then by false positives removed. Aim for zero known losses. Flag even one for author review. Never count skipped or failed requests as successful judgements. If no genuine errors were labelled, report retention as unknown. Replay measures retention among existing findings and cannot measure errors missed by screening.
- [x] Present the comparison for an explicit decision. Retain the current workflow if the gain is small or the risk unacceptable. No automatic filtering or integration into overnight mode in this task.

## Verification

Record commands, tool versions, results and limitations per stage. Run formatting, Clippy, Rust and Qt integration tests and package checks with local proofreading enabled and disabled. Use synthetic fixtures for automated tests. Run live comparisons only on authorized material. Review the [proofreading design](../../PROOFREADING.md) and update it with accepted decisions.

### PR-09b/c evaluation design

Used the authorized public example and the completed overnight scan. The author classified 226 of 227 findings, comprising 114 genuine errors, 103 false positives and nine intentional usages. One occurrence remained unclassified. Five scenes had since changed. A private checkout at the original revisions supplied all 52 findings in those scenes. The replay used the original report by path and did not update its review state.

For the first replay, use Qwen3 4B Instruct 2507 Q4_K_M on an RTX 3070 with 99 requested GPU layers. It fits on the card and tests a faster second opinion than the original Gemma 4 31B scan. Results apply only to this reviewer and model. Both prompts used llama.cpp 7b923e6, temperature zero, seed 44 and a 112-token reply limit. The controls were selected before scoring. The other findings were held out from prompt examples, although their aggregate category counts informed the design. This is a single-book experiment.

The three known construction and context examples are part of the full results. A separate disposable fixture used the author's five previously supplied chapter 8 excerpts with manually anchored reports. These shorter excerpts test retention only, without the original full scenes. Neither the fixture nor the raw model output is in the repository.

### Verdict format pilot

The initial boolean `dismiss` field proved unreliable. The model repeatedly described a real duplicate as ungrammatical while setting the flag to true. The generic and check-specific prompts would have discarded 107 and 104 genuine findings respectively out of 109 successfully judged for each prompt. Treat these as a format failure. Preserve the pilot separately. The second version asks for `POSSIBLE_ERROR` or `VALID_AS_WRITTEN` after the evidence and reason. Only the latter proposes dismissal. The prompt version prevents mixing these responses with the pilot during resume.

Both revised prompts retained all five seeded defects in the separate control fixture. The second comparison uses the same book as the pilot, so it is exploratory. For a separate assessment, exclude the three development controls and both repetition categories inspected while diagnosing the pilot.

### Implementation checks

Linux, Rust 1.85.0, GCC 13.3 and Qt 6.4.2. Used separate CMake directories for both runs.

- `CARGO_NET_OFFLINE=true RUSTAAJA_BUILD_DIR=target/report-tests ./test.sh -DRUSTAAJA_LOCAL_PROOFREADING=ON` passed 139 Rust tests and 14 Qt and package suites. Two ignored Rust worker entry points ran through their parent tests.
- `CARGO_NET_OFFLINE=true RUSTAAJA_BUILD_DIR=target/review-off ./test.sh -DRUSTAAJA_LOCAL_PROOFREADING=OFF` passed 106 Rust tests and 13 Qt and package suites.
- `cargo fmt --all -- --check`, `git diff --check` and `cargo clippy --locked --offline --all-targets` with `--features local-proofreading` and separately `--no-default-features`, both with `-- -D warnings`, passed.
- Controlled workers covered missing screening model, active-run rejection, external reports, ambiguous or stale evidence, uncertain and addressed findings, duplicate keys, invalid replies, interrupt and resume, incompatible settings, unchanged inputs and private output. No GUI changes or physical desktop checks for this CLI task.

### Revised comparison and recommendation

Ran `proofread --reverify /path/to/RUN_ID/report.json --model /path/to/Qwen_Qwen3-4B-Instruct-2507-Q4_K_M.gguf --gpu-layers 99` on the frozen book. The two prompts covered 227 original findings each in 268 seconds combined. Peak worker resident memory was 2,767,444 KiB (2.64 GiB, excluding GPU memory). No missing or stale inputs. An independent tally against the sidecar verified the occurrence keys and scores.

| Reviewer | Genuine retained / judged | Genuine lost | False positives dismissed / judged | Intentional retained | Undecided retained | Failed |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Keep all | 114/114 | 0 | 0/103 | 9/9 | 1/1 | 0 |
| Generic | 112/112 | 0 | 2/103 | 9/9 | 1/1 | 2 |
| Check-specific | 109/111 | 2 | 0/102 | 9/9 | 1/1 | 4 |

The generic prompt dismissed one punctuation and one possessive-style false positive. Both losses with the specific prompt were agreement findings. Both prompts kept the genuine contextual wrong-word control and missed the perception-verb and ellipsis false positives. On the 223 paired successes, generic lost 0/111 genuine issues and removed 1/102 false positives. Specific lost 2/111 and removed 0/102. Excluding the development controls and repetition categories, generic lost 0/105 and removed 2/101, while specific lost 2/104 and removed 0/100. All denominators exclude failed answers.

**Author decision.** Keep the CLI experiment separate. The small gain from the generic prompt does not justify filtering. The specific prompt lost genuine findings without removing any false positives. No production filtering or additional model trial was enabled.
