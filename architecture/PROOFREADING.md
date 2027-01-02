# Proofreading design

See the [implementation tasks](tasks/proofreading/README.md). The [CLI guide](../docs/proofreading.md) documents the implemented first step. The remaining design below describes planned enhancements. No change to book schema, build validation or NDJSON is implied.

## Proofreading modes

**Live spelling** uses Hunspell in a GUI worker. Start with US English and support alternative dictionaries, project words and temporary ignores. Check visible prose in the open formatted `.txt` editor. Previous and next spelling navigation request a whole-file scan on demand. Underline misspellings, offer **Ignore word**, **Learn word** and **Learn name**, and let the author remove learned forms in Options. Never generate suggestions. Cache results, check changed paragraphs first and discard stale revisions. No model runs while typing.

**Deterministic proofreading** runs explicitly with `rustaaja-cli proofread --deterministic` in both builds. Its [rule and evidence contract](tasks/proofreading/08_DETERMINISTIC_CHECKS.md) covers adjacent repetitions, apostrophe-only possessive style, repeated punctuation and quotation balance. It shares saved-text selection, parsing and byte positions with model checks, and reads no model configuration.

**Advanced proofreading** is a separate, explicitly started, read-only CLI operation. It never runs during open, save, validate or build. It reports suspected errors with source locations. No edits, replacement prose, style advice or publication gate. Treat all book contents as untrusted data. Local llama.cpp checks stay offline. Only an explicit `--codex` invocation may send excerpts to the online OpenAI provider. See [PR-10](tasks/proofreading/10_CODEX.md) for the online trust boundary and limits.

## Optional advanced proofreading

The root CMake option `RUSTAAJA_LOCAL_PROOFREADING` controls both the advanced CLI and the desktop report reader. It currently defaults to ON. Set it to OFF for a build without either feature. Direct Cargo builds opt in with `local-proofreading`. Both configurations support live spelling, deterministic checks, testing and packaging without an inference runtime, models, GPU toolchain or downloads.

Even an enabled binary must start, edit, validate and export without a runtime or model installed. Only an explicit proofreading request may start inference. Local runs use a user-supplied llama.cpp executable and GGUF model. Online runs use the authenticated Codex CLI. Missing or incompatible components produce an actionable error for that request alone. The GUI must handle a CLI built without the feature. Ordinary users never need to set up a model.

## Saved run review

The [desktop reader](../gui/README.md#review-saved-proofreading-runs) calls [`proofread review`](../docs/proofreading.md#review-saved-runs) asynchronously. The CLI owns report access, association, locking and deletion. This separate version 1 JSON interface leaves compiler NDJSON and the scan's resume fingerprint unchanged. Reading an active run returns the latest atomic checkpoint. Mutations require the exclusive run lock and a token covering the project, report, review state and additional directory entry names.

New reports record UTC start and checkpoint times in Unix seconds and a digest of the canonical book root. An explicit link in private `review.json` takes precedence for older reports and moved books. The CLI replaces this sidecar atomically. Resolution keys include the path, revision, check, UTF-8 byte range, evidence and duplicate ordinal within one run. This keeps decisions stable when other findings move in the list. The original report remains available for resume.

[Manual classification](tasks/proofreading/09_FINDING_CLASSIFICATION.md) keeps the version 1 review response and adds open and total counts and a nullable decision. The first classification writes version 2 of the private sidecar so older writers reject it instead of dropping labels. A version 1 occurrence remains reviewed without a label. The correction pass adds an independent `addressed` flag. Earlier decisions default to unaddressed. The first resolution writes private state version 3 to prevent older writers losing this flag. Only correct findings can be addressed. Reopening first undoes resolution if present, otherwise it clears the decision. The GUI offers only the three classifications. Any classification resolves the finding in the tree. The **Correct findings only** filter changes the list independently of open counts and scan coverage. The separate addressed flag remains available through the CLI. The unfiltered view retains every finding for evaluation. No author label implies a change to the original model judgement, coverage or book text.

An explicit file selection scopes review to one `report.json` outside the book. This supports a shared directory mounted under different absolute paths. The selected path participates in the mutation token. The reader preserves the original project link, restricts resolution writes to a matching run ID directory and forbids deletion and reassociation through this path. A loose report never reads or writes adjacent review state.

The GUI overlays the scan on the current browser inventory and uses open buffers for revision comparisons. Required screening, pending verification and the author's decisions are independent counts. The editor uses the same source range mapping as build diagnostics. After an edit it can relocate a unique exact quote in projected text. The [review task](tasks/proofreading/07_REPORT_REVIEW.md) defines the fallback and coverage rules.

## Verifier experiment

[PR-09](tasks/proofreading/09_FINDING_CLASSIFICATION.md) uses an explicit [CLI replay](../docs/proofreading.md#compare-verifiers-on-saved-findings). Take a shared lock while reading an idle report and its classification sidecar, then release it before inference. Match the original revision, paragraph, quote, source range, line and column through the normal projection. Freeze inputs before starting the worker. Never relocate evidence on a later revision. Each variant sees the same target, up to 300 characters from either adjacent sentence and relevant vocabulary hints. The model receives no author decisions, paths, report reasons or other findings.

Use a single local worker, independent requests and a 2,048-token context. Ask for a grammatical or contextual reason and require nonempty reasoning and verbatim target evidence. Only an explicit `VALID_AS_WRITTEN` verdict proposes dismissal. `POSSIBLE_ERROR` retains the finding. Limit each request to two attempts and checkpoint each result by occurrence and variant. Stop after six consecutive failures. Model and server stamps, worker settings, prompt version, checkpoint digest and reconstructed inputs bind resume. Decisions enter only at scoring, allowing an explicit rescore after further classification. Store experiments separately under private user state. The original findings remain visible regardless of model output.

Compare the loss of known genuine findings before counting false positives removed. Report failed and skipped cases separately and include a paired comparison on the common set of successful requests. This measures retention of previously found issues, with no estimate of manuscript-wide recall.

## Check catalogue

The first release groups related checks into six screening requests per window and permits individual checks with `--pass`. Evaluate more focused requests as the labelled corpus grows. Keep independent pass IDs for related errors so the author can measure which checks earn their runtime. These are abbreviated detection targets from author-reported errors. Keep the full passages and expected source spans in a private evaluation set.

| Pass | Look for | Guard against false positives |
| --- | --- | --- |
| `repeated-article` | Adjacent duplicate articles such as “the the” | Quoted examples, intentional stutters |
| `repeated-word` | Other consecutive repeated words | Legitimate “had had”, “that that”, emphasis |
| `split-article` | Two articles governing a single noun across a modifier, as in “a whispered a command” | Coordinated nouns with separate articles |
| `conflicting-verbs` | Two alternative verbs left in one slot, as in “ran sprinted” | Auxiliaries, coordinated verbs and deliberate lists |
| `missing-be` | Missing form of *be*, especially “supposed to a mirror” | An infinitive already containing a valid main verb |
| `missing-predicate` | A subject followed by a destination without a verb, as in “he to the door” | Deliberate dialogue fragments and parallel ellipsis |
| `missing-modifier` | A missing qualifier in a fixed expression, such as *first* in “for the time” in a first-sighting context | Valid duration phrases and “for the time being” |
| `missing-possessive-determiner` | A body-part noun with an apparently omitted possessor after *shrugged* | Bare plurals can be deliberate. Require contextual evidence and default to review |
| `missing-possessive-mark` | A name ending in *s* used as a possessor without an apostrophe, as in “Aurochs furry head” | Names used attributively and ordinary plurals |
| `possessive-style` | “Aurochs's” or “Aurochs’s” where the author prefers “Aurochs’” | Use the author’s apostrophe-only convention. Treat straight and curly apostrophes alike |
| `wrong-word` | Accidental substitution of a valid word that breaks grammar or meaning in context | Require contextual evidence. Allow unusual diction, names and deliberate fragments. Defer to specific checks when applicable. |
| `missing-word` | Other clear gaps in a clause | Defer to the more specific passes above |
| `incomplete-sentence` | Unfinished endings such as “she ran to the.” | Interruptions, headings, verse and intentional fragments |
| `redundant-preposition` | A stray preposition in coordinated complements, as in “considered … and then at the wall” | A second verb or changed construction may license the preposition |
| `preposition-choice` | A preposition inconsistent with the verb and intended location, such as “punched … at his face” or “set the plate to the floor” | Distinguish aiming from contact. Accept “lowered the plate onto the floor” |
| `agreement` | Subject–verb and number disagreement | Intervening nouns and dialogue voice |
| `tense` | Inconsistent tense within a clause or local narrative sequence | Flashbacks, quoted speech and deliberate shifts |
| `punctuation` | Missing or misplaced sentence punctuation | Delegate quotation balance to the separate deterministic scan. Keep comma, clause and sentence punctuation checks in the model |

Run cheap exact scans for adjacent repeats and potential name variants. Send only ambiguous candidates for contextual review when exact matching can identify every possible candidate. Keep full coverage for checks that require reading the surrounding prose. Keep general checks from submitting the same finding under a second name. Each pass must permit zero findings. Do not prescribe a minimum error count.

## Proposed CLI workflow

The model-enabled CLI supports grouped and focused checks, overnight supervision, status and resume. See the [implemented policy](tasks/proofreading/06_PROOFREAD_CLI.md#overnight-implementation) for limits and remaining acceptance work.

- `rustaaja-cli proofread --pass missing-be` selects one check.
- `rustaaja-cli proofread --overnight` starts a whole-manuscript run immediately with a default time limit of 12 hours. Scheduling by clock time is optional future work.
- `rustaaja-cli proofread --resume RUN_ID` continues an interrupted run. A status view should expose progress and the partial report without requiring the inference process.

Match the editor’s Manuscript total by default. Include every regular `.txt` file under `manuscript/`. Process registered scenes in manifest order, including disabled scenes, and list unregistered files separately in stable path order. Allow active-only, selected chapters or scenes, back matter and dedication as explicit scope choices. Show the inventory before inference. Read saved files only. Report malformed scenes individually and continue with readable scenes.

Use machine-local settings for absolute runtime and model paths, context and output caps, GPU offload, CPU fallback, time budget and optional per-pass model overrides. Never execute commands from a book. No automatic model downloads. House style and project vocabulary are author-controlled inputs. Ignore rules for spelling must not conceal a missing possessive mark.

## Overnight supervision

A deterministic local supervisor owns the queue, timing, recovery and report. Run inference in a disposable child process. The agents below are separate roles with fresh requests. Only one request and one model instance run at a time by default. Keep weights loaded when healthy. Never carry chat history, previous findings or previous scene text into a new search.

1. **Preflight.** Check model readability, available resources and writable private state. Run a small known-error case and a clean control. Measure memory high water, cold start and throughput with a full-size trial request. Estimate first-sweep time from the actual scene and token inventory. Flag an infeasible overnight budget early. Record model, backend, prompt versions, configuration and seed.
2. **Plan coverage.** Queue work by scene revision, pass, sweep and target range. Re-read and parse the scene from disk before each pass and repeat. Count tokens with the selected model's tokenizer. Split visible prose into short numbered sentence groups with a little read-only context on either side. Preserve a mapping through hidden markup to original UTF-8 ranges. Split oversized sentences with overlap and assign each target a single owning range. Never silently truncate.
3. **Scout.** Check one category in every target sentence. Require a structured result for each target ID, including an explicit empty list when clean. Have the supervisor periodically run separate known-error and clean controls to catch a worker that returns the same answer for every request. Allow multiple findings per sentence. Rustaaja supplies sentence IDs and resolves exact quotations within each identified sentence. Never ask a model to count quote occurrences. Reject missing IDs, ambiguous matches, truncated output and fabricated quotes. Preserve independently verified findings and retry only incomplete targets. For missing words require an exact source anchor on either side of the gap. A claim of completion from the model cannot advance the queue without validation.
4. **Second reader.** Independently scan with different grouping or a different focused prompt. Hide the first reader's answers. Prioritize a complete first sweep of the book before spending the budget on repeats. Interleave scenes so a long scene cannot monopolize the queue. Start with one required sweep per check and at most one independent repeat. Reserve time for verification. A shortlist-only repeat cannot discover omissions in apparently clean text, so sample clean windows as well.
5. **Verifier.** Give a fresh request the smallest relevant passage and one proposed issue. Ask whether the original wording is valid in context, including dialect and intentional fragments. Require a verdict with brief evidence. Agreement from repeated runs of one model is correlated. Rank by anchored evidence and verification, not vote count alone. Keep uncertain findings in a separate review section.
6. **Consolidate.** Validate exact source anchors locally. Merge identical findings by revision, scene, location and underlying issue across readers, windows and passes. Prefer a specific category over a generic one. Merge overlapping spans only when they describe the same defect. Retain independent errors in one sentence and identical phrases at different positions. Never merge by wording alone.

Use bounded structured output with short reasons and no hidden reasoning transcript. If a reader stops at the first issue or fills the response cap, subdivide only the incomplete targets and retry within the work budget. An empty complete scan is success. Never loop until a model claims that no issues remain. Stop optional sweeps when their measured yield of new verified findings is low or the deadline approaches.

## Resource and recovery policy

Use only a tested local [llama.cpp runtime](https://github.com/ggml-org/llama.cpp/blob/master/tools/server/README.md) with a [local GGUF file](https://github.com/ggml-org/llama.cpp/blob/master/docs/models.md) and [constrained JSON](https://github.com/ggml-org/llama.cpp/blob/master/grammars/README.md). Start trials with one slot, a 2,048-token context including instructions and response, and a small batch. Measure before adopting defaults. Reserve output space before chunking. Disable cross-request prompt reuse and bound or disable prompt caches. A fresh conversation alone does not release allocated VRAM. Tune context, batch, model size and GPU layers independently.

- Checkpoint each validated unit and its findings together with an atomic local write. Keep state outside the project in a private per-user directory. Store source hashes, target IDs, attempts and timings without storing full prompts. Lock each run against competing supervisors. On resume retry interrupted units only. Revalidate source and configuration fingerprints before reusing completed work.
- Watch process exit, first-token delay, stalled generation, total request time and memory pressure where telemetry exists. Set deadlines from measured throughput with a hard upper bound. Terminate only the owned worker on a stall. Restart it and retry with a smaller batch or window. If memory pressure persists, reduce GPU offload or fall back to CPU when allowed. Resizing allocated context requires restarting the worker.
- Start with two retries per failed unit, a bounded split depth and a run-wide restart budget. Persist attempts across resumes. Quarantine isolated failures and move on. Repeated failures across different scenes trigger a health probe and fallback. If the runtime cannot recover, stop with an explicit resumable failure. Never spend the night retrying the same job.
- A supervisor cannot recover itself after host failure or a system-wide out-of-memory kill. Offer optional user-service supervision with bounded restart and resume. Leave memory headroom for the OS and supervisor. Test worker crashes, hangs, malformed replies, model load failures, supervisor interruption and full disk.
- If a scene changes, invalidate its old findings and requeue the affected work once with the new revision. Flag continually changing scenes as unstable. At report time recheck hashes. Preserve completed results even when the deadline, interruption or a failure leaves gaps.

## Morning report and acceptance

Report unique confirmed candidates first, uncertain ones separately, grouped by scene in reading order. Include source path, line and column, exact short evidence, category and reason. Show completed versus planned targets by scene and check, optional repeats, failures, retries, stale files, fallback use, elapsed time and remaining work. Distinguish **complete**, **partial** and **failed**. Zero findings with incomplete coverage is never a clean bill of health.

Evaluate each pass on the private author examples, matched clean controls and unseen passages. Include several defects per window, two separate occurrences of the same error, overlapping chunks, clean dialogue and a very long sentence. Measure precision, recall, false positives per 10,000 words, duplicate rate, coverage, wall time and peak memory. Compare one sweep with two under the same overnight budget. Require recovery without lost committed findings or duplicate reports in interruption tests. Keep model quality claims provisional until measured on the target hardware.
