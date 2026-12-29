# PR-06 — Optional advanced proofreading CLI

## First implementation

The author approved the [chapter 8 configuration](05_CHAPTER_08.md) as a first step. See [running the CLI](../../../docs/proofreading.md). The advanced feature stays off by default. Book schema, compiler events and the GUI remain unchanged.

- The CLI shares the probe's Linux Unix-socket transport and check catalogue. The default configuration uses the same model for both stages. The author supplies the GGUF path outside the book. Recommend Gemma 4 31B IT Q4_K_M with 16 offloaded layers on the tested RTX 3070. A separate 26B-A4B screen with automatic fitting can trade precision for speed. Switch once after all screening, keeping only one model resident.
- Use six groups in catalogue order as returned by `proofread --capabilities`. Preserve the benchmark's forward prompt, seeds 42 and 44, 500-word target, 2,048-token context, 128 batch and microbatch, eight threads, 384 screening tokens and 64 verification tokens. Tokenize the rendered prompt with eight extra tokens of headroom. Restrict screening replies to ordered local IDs or zero. `--pass` narrows both prompts to one check.
- Merge screening hits by paragraph. Request a fresh review with adjacent context and no access to the prior flags. Require one unique exact quote in visible target text or zero. Retry unanchored quotes without context. Keep unresolved targets separate. A verified quote identifies text for review and does not prove the screening category. The first step can miss additional defects in one paragraph.
- Save versioned JSON atomically under a private per-run directory outside the project. Lock the directory while writing. Validate source and configuration fingerprints before resume. The fingerprint includes the project location, markup, selected scene revisions, ordered checks, runtime and model paths, file identities, sizes and modification times. The per-scene revision is SHA-256 over JSON-encoded source text. Recheck source before publishing results. Store evidence and coverage without prompts or full manuscript snapshots.
- Limit startup to 120 seconds, template and tokenizer calls to 15 seconds each and completions to 150 seconds. Allow a single worker restart after request failure per invocation. Report unfinished coverage. A forced stop can leave the last snapshot marked running. Status checks the directory lock to recognize an interrupted run.

## Next steps

Keep the open tasks below for broader acceptance. Prioritize per-check labelled evaluation and sustained unattended runs on representative books. Measure changes against both edited passages and clean controls. See the [design](../../PROOFREADING.md) for longer-term operating limits.

## PR-06a — Invocation, scope and source locations

- [x] Implement explicit single-pass and whole-manuscript requests. Keep inference out of startup, live spelling, validation and builds. Load only user-configured local runtime and model paths.
- [x] Inventory saved manuscript text, including disabled and unregistered files. Implement the approved scope selectors. Show planned coverage and record unreadable or malformed inputs individually.
- [x] Re-read each scene before every pass and repeat. Map visible prose to original UTF-8 spans. Use the model tokenizer, reserve prompt and output space, and split into numbered target sentences with bounded neighboring context. Split oversized targets without silent truncation.
- [x] Test Unicode, hidden markup, repeated phrases at distinct offsets, missing files, mid-run changes and long sentences.

## PR-06b — Independent checks

All 18 checks are selectable individually. Add labelled positive and negative quality tests for each [catalogue entry](../../PROOFREADING.md#check-catalogue).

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
- [ ] `wrong-word`
- [ ] `missing-word`
- [ ] `incomplete-sentence`
- [ ] `redundant-preposition`
- [ ] `preposition-choice`
- [ ] `agreement`
- [ ] `tense`
- [ ] `punctuation`

Use deterministic scans for adjacent repeats and potential name variants. Resolve exact quotes locally within sentence IDs and test ambiguous quotes, invalid siblings and partial retries. Apply the author’s possessive convention and keep valid alternatives out of definite errors. Require results for every target, allowing zero or multiple findings. Reject unsupported anchors, malformed replies, missing IDs and incomplete responses. Test a worker that stops after the first defect and one that invents issues on clean text.

## PR-06c — Overnight scheduling and verification

- [x] Implement explicit overnight mode with preflight controls, a throughput estimate, deadline and reserved verification time. Interleave scenes and prioritize mandatory coverage before repeats.
- [x] Run scout, independent second reader and verifier sequentially with one resident model and fresh request contexts. Keep the first reader’s findings hidden from the second. Include apparently clean passages in repeat sampling.
- [x] Bound retries, subdivisions and optional sweeps. Track new verified findings per repeat and stop low-yield repetition. Run periodic independent clean and known-error controls.
- [x] Merge duplicates by revision, scene, location and underlying issue. Keep distinct occurrences and independent defects. Require exact evidence and separate uncertain verdicts. Test duplicate reports across chunks, categories and readers.

## PR-06d — Recovery and morning report

- [x] Atomically checkpoint completed windows and paragraph reviews outside the book. Lock runs, support resume and independent status inspection, and reject changed source revisions.
- [x] Persist attempts, publish a final report on graceful cancellation and bound requeues for changing files.
- [x] Supervise the owned process. Detect stalls, crashes, malformed replies and memory exhaustion. Retry within finite per-unit and global budgets. Reduce batch or context, reduce offload or use CPU when allowed. Quarantine isolated failures. Persist completed work and stop with a resumable error if recovery fails.
- [x] Produce a human-readable morning report and the approved machine-readable output. Include source anchors, category, evidence, uncertainty, elapsed time, coverage by scene and check, retries, fallback, omissions and remaining work. Distinguish complete, partial and failed runs.
- [x] Test forced worker and supervisor termination, restart, timeout, out-of-memory simulation, full disk, deadline expiry and stale source. Verify completed units survive, retries remain bounded and incomplete coverage never reports a clean run.
- [ ] Run a representative overnight trial where hardware permits. Record quality, throughput, recovery and resource use. Document unattended invocation, optional user-service supervision, resume and private report cleanup.

## First-step checks

- Rust 1.85.0, offline dependencies. `cargo fmt --all -- --check`, `git diff --check` and `cargo clippy --locked --offline --workspace --all-targets -- -D warnings` passed. Repeated Clippy with `--features local-proofreading`.
- Ran `./test.sh -DRUSTAAJA_LOCAL_PROOFREADING=OFF` and `ON` with separate build directories. Both passed all 12 Qt and package tests. Rust passed 98 tests disabled and 116 enabled. The two ignored test entry points are stand-in workers invoked by their parent tests. The packaged CLI rejected `proofread` when disabled and advertised version 1 capabilities when enabled.
- Controlled workers exercised a model switch, fresh contexts, retries after an adjacent quote, ambiguous evidence, UTF-8 ranges through inline styles, oversized input splitting, missing and malformed files, stale input, worker crashes and supervisor termination. A second writer could not acquire the run lock. Resuming after forced termination kept completed screening.
- Replayed the archived chapter 8 experiment's local completions against the packaged CLI. Matched each generated request to the original request including prompts, grammar, seed and output budget. With 31B screening, 13 and 4 paragraphs reached verification in scenes 01 and 02. With 26B screening, 25 and 2 reached verification. Both recovered all five edited lines and retained the scene 02 control flag. The faster combination also retained scene 01 line 13. This replay used the previous experiment's responses and provides a regression check, not independent evidence of model quality.
- Live Gemma 4 31B IT Q4_K_M trial with llama.cpp `7b923e6`, 16 GPU layers, RTX 3070 and 30 GiB sandbox. The development CLI ran `proofread --chapter manuscript/part-one/chapter-08` on the author's edited example. It completed 42 screening windows and 17 paragraph reviews in 744 seconds while other tests also ran. The verified source ranges and evidence matched the packaged replay. Scene 01 retained exactly lines 51, 75, 77, 87 and 89. Scene 02 retained line 11. The packaged CLI repeated the scene 02 agreement check live in 26 seconds and retained the same line. Count this as a control flag requiring human judgement. Both scene SHA-256 hashes were unchanged. No overnight trial or general quality estimate was attempted.

## Overnight implementation

See [overnight mode](../../../docs/proofreading.md#overnight-mode) for invocation, supervision and recovery. The optional CLI uses the existing llama.cpp transport and requires no new library or service.

- Reserve the last quarter of the 12-hour default budget for verification. Rotate mandatory work across scenes before spending spare time on an independent reverse reading. Use fresh contexts, one resident worker and seeds 42, 43 and 44 for the two readers and verifier respectively. Repeat at most once per window in batches of 12. Stop after a batch yields no new confirmed evidence. Estimate screening time from the first real window. The estimate can be optimistic for short opening scenes.
- Collect sentence IDs across check groups. Verify each candidate once with adjacent context and retry ambiguous evidence without context. Keep valid siblings when another quote fails. Treat a full eight-item response as potentially truncated. Merge identical spans for the same check and equivalent repeated-word and repeated-article reports. Keep unrelated checks distinct. The verifier can clear a candidate. Silence from a reader cannot establish semantic coverage.
- Test the worker against a clean and a known-error control at startup and periodically. Bound each unit to three attempts and the run to six worker failures. Reduce batch size and offload on recovery. CPU fallback requires explicit consent. Persist progress before and after work, including exhausted units. Allow a changed scene one fresh inventory and discard obsolete evidence. Keep reports outside the book.
- Rust 1.85.0 passed offline formatting, Clippy with warnings denied in both feature configurations, and Git whitespace checks. Ran `./test.sh -DRUSTAAJA_LOCAL_PROOFREADING=OFF` and `ON` in separate build directories. Rust passed 106 and 129 tests respectively. Two ignored worker entry points run through their parent tests. All 12 Qt and packaging checks passed in each configuration.
- Controlled workers exercised a missed first reading, duplicate categories, low repeat yield, partial evidence, a changing source, a crash, failed controls, an expired deadline and SIGTERM with resume. Simulated exit 137 tested GPU reduction and opt-in CPU fallback. A file-size limit simulated a failed checkpoint write and preserved the previous report. These simulations do not measure real device exhaustion or disk capacity.
- Two live trials used Gemma 4 31B IT Q4_K_M, llama.cpp `7b923e6`, 16 GPU layers on an RTX 3070 and a 30 GiB sandbox. Chapter 4 scene 02 of the public example (241 words) completed in 128 and 163 seconds. Both covered six required and six repeat windows, passed both controls and retained one wrong-word candidate on line 11 without duplication. The latter run reported 18,302,468 KiB peak worker RSS and zero worker failures. The source SHA-256 stayed unchanged. Full-night stability and manuscript-wide precision and recall remain unmeasured.

## Verification after the first manuscript run

- The original eight-hour run completed 1,410 screening units and reviewed 616 of 728 sentences. The new default allows 43,200 seconds. Settings and explicit command-line limits retain priority. The separate deterministic scanner handles quotation balance. Model punctuation instructions exclude balancing while retaining other punctuation checks.
- The second overnight prompt uses the 18 check IDs with short shared constraints. Focused passes retain their full definition. Both model modes use [project vocabulary](../../../docs/proofreading.md#dialogue-and-project-vocabulary) only during verification. Read the bounded vocabulary once through project-safe file access, and send only matching words from the target as data. Drop hints before sacrificing context. The normalized vocabulary and prompt version participate in resume checks. Reports omit the dictionary and remain readable after prompt changes.
- Timed eight direct verification requests per variant with llama.cpp on the RTX 3070 using Gemma 4 31B IT Q4_K_M, 16 GPU layers, 2,048 tokens, batch 128, seed 44 and no prompt cache or dictionary hints. The original prompt used 3,330 input tokens and took 121.09 seconds in total. The first compact prompt introduced a false positive on a participial modifier. Clarifying the allowed grammar yielded 1,738 input tokens and 92.33 seconds. This version cleared the modifier, found the competing verbs, retained a false positive on an omitted object relative pronoun and missed an extra apostrophe. These isolated requests exclude startup, screening and retries. They do not measure whole-book accuracy or establish 12-hour completion.
- Rust 1.85.0 passed `cargo fmt --all -- --check`, `git diff --check` and offline locked Clippy for all targets with warnings denied in both configurations. Ran `cargo test --locked --offline --lib --test proofread --test deterministic` with and without `--features local-proofreading` (37 and 16 passed, one worker entry point invoked by parent tests). Both CMake bundles passed the diagnostics and bundle CTests. The packaged CLI read the previous report using `--status`. Controlled workers verified that learned words still receive findings, unrelated vocabulary stays out of requests, oversized hints fall back to the original context and changed vocabulary prevents resume.
