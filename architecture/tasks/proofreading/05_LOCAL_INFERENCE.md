# PR-05 — Optional local inference feasibility

**Requires** PR-04. Read the [optional feature boundary](../../PROOFREADING.md#optional-advanced-proofreading) and [resource policy](../../PROOFREADING.md#resource-and-recovery-policy).

- [x] Propose one explicit CMake opt-in, off by default, mapped to a non-default Cargo feature. Cover direct Cargo builds, GUI builds, combined build and test scripts, packages and capability detection. Exclude inference code, dependencies, tests and UI from ordinary builds. Keep the existing default commands usable unchanged.
- [x] Prototype a supervised local llama.cpp child process using configurable machine-local executable and GGUF paths. No bundled model, downloads, cloud fallback or shared service requirement. Use a fake worker for deterministic integration tests.
- [x] Trial one loaded model, one request at a time, fresh contexts, constrained JSON and bounded output. Begin with a 2,048-token total context. Compare smaller batches, CPU operation and GPU offload on available hardware. Record runtime and model versions, quantization, startup, throughput, RAM and peak VRAM.
- [ ] Evaluate the [18 checks](../../PROOFREADING.md#check-catalogue) on authorized examples, clean controls and unseen passages. Measure per-check precision, recall and false positives. Compare one sweep with an independent repeat. Estimate overnight duration from measured throughput.
- [ ] Present a recommendation for runtime versions, model requirements, budgets, configuration, CLI flags, report format, cancellation, exit codes and GUI compatibility. Record untested hardware explicitly. Obtain approval for public contracts before PR-06.

## Acceptance

- [x] Demonstrate default CLI, GUI, tests and packaging without any inference software, model, GPU or inference-specific dependency. Check the dependency graph and package contents.
- [x] Demonstrate the enabled build can edit, validate, export and run ordinary tests without an installed model or runtime. Only an explicit proofread attempt should report missing inference components.

## Feasibility result

**Open.** The first real CPU trial exposed frequent invalid evidence locations. CPU and RTX 3070 trials are recorded below. A labelled evaluation set is still needed before recommending a default model. Keep the public interface provisional until the author accepts the recommendations below.

### Build boundary

The [probe](../../../cli/src/probe/main.rs) is a Linux-only Cargo example. Its required feature `local-proofreading` has no dependencies and defaults off. The root and standalone GUI CMake projects share `RUSTAAJA_LOCAL_PROOFREADING`. The combined build passes the feature to Cargo, adds the example when enabled and supplies the same flag to the Rust test target. The GUI receives a private compile definition for PR-07. The [first PR-06 implementation](06_PROOFREAD_CLI.md) adds a CLI subcommand to enabled builds. The probe itself introduced no GUI control, book field or NDJSON event. The package file list excludes the example in both builds.

Use separate directories to avoid reusing an enabled CMake cache. Existing unflagged commands still work. To turn the option off in a previously enabled directory, pass `-DRUSTAAJA_LOCAL_PROOFREADING=OFF`.

```sh
RUSTAAJA_BUILD_DIR=target/ordinary ./test.sh
RUSTAAJA_BUILD_DIR=target/advanced ./test.sh -DRUSTAAJA_LOCAL_PROOFREADING=ON
cargo test --locked --features local-proofreading --example proofread-probe
cargo build --release --locked --features local-proofreading --example proofread-probe
```

### Private evaluation procedure

Use a trusted absolute path to the executable and a local instruction-tuned GGUF with an embedded chat template. The prototype uses system `/usr/bin/curl` for HTTP framing and deadlines. Test with curl 8.5 or later with Unix socket support. No package or model is downloaded. Keep inputs outside the repository. In the following command the variables refer to local paths supplied by the operator.

```sh
target/release/examples/proofread-probe --server "$LLAMA_SERVER" --model "$GGUF" \
    --cases "$LABELLED_CASES" --batch 128 --gpu-layers 0 --timeout 90
```

- Supply a UTF-8 JSON array up to 8 MiB. Each object has `pass` (one of the 18 [catalogue IDs](../../PROOFREADING.md#check-catalogue)), `text` (one nonblank passage, up to 1,024 UTF-8 bytes) and `expected` (an array). Each expected item has an exact `quote` up to 256 bytes and a one-based `occurrence` among non-overlapping exact matches. Use an empty array for clean controls. Anchor omissions across the gap. Keep each window below eight findings. The evaluator rejects responses that reach the cap. No labels enter a prompt. After PR-08, supplied labels still use occurrence numbers. Predictions require a unique verbatim match in the evaluated passage. Reject ambiguous or fabricated predictions individually and count them under `rejected`. The trials below measured the earlier occurrence-based scoring.
- Cover each check with positive cases, matched clean controls and held-out examples. Include intentional repetitions and distinct errors sharing wording. Use the author's apostrophe-only convention for names ending in s in style trials. Keep style findings separate from grammatical defects.
- One [supervised process](../../../cli/src/proofread/server.rs) loads a model with one slot, offline mode, no agent, UI, prompt reuse or context shifting. It listens on a private Unix socket in a mode-0700 directory. Each request contains only one instruction and the current passage. The second sweep changes direction and seed without access to earlier responses.
- Initial context is 2,048 tokens with 384 reserved for output. The worker must return schema-constrained JSON, a normal stop and token usage within budget. The probe checks usage after generation. PR-06 must tokenize and split before submission. No context truncation is accepted. Startup has a 120-second deadline. Per-request timeout defaults to 90 seconds and replies are capped at 64 KiB. Failure ends the probe with a nonzero exit. The supervisor kills and reaps its child on ordinary exit. Linux parent-death handling also terminates the worker if the supervisor dies. Abrupt termination may leave the socket directory behind.
- Output contains aggregate JSON lines only. The first summary scores a single sweep. The second scores the union by case, quote and occurrence. Compare precision, recall, false positives per 10,000 whitespace-delimited words and duplicate rate. Undefined ratios are null. Exact scoring penalizes alternate quote boundaries. Review discrepancies privately. The probe reports startup, elapsed time, token counts, output tokens per wall second and worker peak resident KiB. Never treat a partial stream from a failed run as complete.
- Repeat with batches 128 and 64 on CPU. Where supported, start with a small explicit GPU layer count. Record server commit, model revision, quantization, chat template, context, batch, peak RAM and separately sampled GPU memory for each trial. Preserve headroom for the OS and supervisor. Project a first sweep using measured seconds per representative window times actual window counts per check, plus startup. Budget repeats and verification separately. No speed or quality estimate is justified yet.

### Candidates for the first trial

Start on CPU with [Qwen3-4B-Instruct-2507](https://huggingface.co/Qwen/Qwen3-4B-Instruct-2507) in [Q4_K_M GGUF](https://huggingface.co/bartowski/Qwen_Qwen3-4B-Instruct-2507-GGUF). Its 2.50 GB file leaves room in the 6 GiB test container for runtime buffers. The model generates direct responses without thinking blocks, useful with the short JSON output budget. On a larger host compare [Qwen3.5-9B](https://huggingface.co/Qwen/Qwen3.5-9B) with thinking disabled ([5.68 GB Q4_K_M](https://huggingface.co/unsloth/Qwen3.5-9B-GGUF/tree/main)). File sizes exclude runtime memory. Neither model is required or bundled.

Run the same cases independently on each candidate. Compare missed omissions and preposition errors alongside false alarms on deliberate fragments, valid repeats and house style. A verifier that only sees flagged passages can reject false positives but cannot recover missed errors. Use a second full pass on weak checks if time permits. Keep only one model resident at a time.

For example, 100,000 words at 150 words per window, 17 checks and two sweeps take 22,678 requests. An eight-hour run allows about 1.27 seconds per request before overhead, overlap or verification. This is a target for measurement, not a prediction.

### One-scene CPU trial

- Used the public example, part one, chapter 4, scene 2 (241 words by `rustaaja-cli stats --by-scene`). Split at a paragraph boundary into two windows of 647 and 703 bytes. This was an unlabelled diagnostic run. Empty expected lists were placeholders. Do not interpret aggregate accuracy scores from this run.
- Verified the SHA-256 of the author's Qwen3-4B-Instruct-2507 Q4_K_M against the [pinned download](../../../download-models.sh), revision `ae44f08e1392f39c0e474af10c3ff8355c8b6688`. Used its embedded template with llama-server `7b923e6`, 2,048 tokens, batch and microbatch 128, zero GPU layers, one slot. The release probe stopped on an unverifiable occurrence. A temporary diagnostic copy recorded rejected responses separately and continued, with eight prompt and generation threads on the i7-12700 performance cores.
- Of 68 requests across 17 checks and two directions, 53 returned empty findings and 15 failed exact source verification (9 forward, 6 reverse). All failed requests concerned the first window. Several assigned large occurrence numbers to unique quotes. Ten distinct check/window pairs had a rejection and five failed both directions. The model repeatedly questioned a valid abbreviated noun across unrelated categories.
- The 17 checks consumed about 131 and 97 seconds of server processing. At that rate 100,000 words with the same window density would take roughly 26 hours for two sweeps before retries or verification. This one scene cannot establish general throughput. Median prompt speed was 133–137 tokens/s and generation speed about 15 tokens/s. Including a separate exploratory real-word typo check, the diagnostic scan took 245.7 seconds plus 1.2 seconds startup and peaked at 4.35 GiB worker RSS. The exploratory check missed a likely typo in both directions. No book data was changed.

- Retried each rejected request once with explicit instructions to count identical copies only. Kept the direction, seed, batch and context fixed. Two of 15 catalogue retries returned empty lists, 13 still failed. Of three exploratory retries, two failed and one produced two verifiable but spurious flags. One failed retry did quote the likely typo in context with a correct occurrence, then claimed a nonexistent third copy. Evaluate each finding independently and keep the request marked incomplete when any evidence fails. Total retry time was 135.9 seconds. For the next experiment, supply sentence IDs and resolve unique exact quotes locally within each sentence. Reject missing or ambiguous matches. This would change the experiment, so compare separately.

### Second CPU trial with five larger models

The same public [241-word scene](../../../examples/wanderers-journal-2/manuscript/part-one/chapter-04/scene-02.txt) and the same two windows as the first trial were used. Each model saw 18 checks per window in two sweeps (72 requests). The eighteenth check asked about accidental real-word substitutions. No expected findings were sent to the model. The likely typo on line 11 was identified during the first trial, so this is a known example. A phrase match can identify the right location even when the predicted category is wrong.

The host was an i7-12700 with an eight-CPU quota and a 30 GiB container limit. Each model ran alone with eight threads for prompting and generation on CPUs 0,2,4,6,8,10,12,14. All SHA-256 hashes matched the [download script](../../../download-models.sh). The 26B Gemma used UD-Q4_K_M and the others Q4_K_M. The runtime was CPU-only llama.cpp `7b923e6`, embedded templates, GPU layers 0, one slot, context 2,048, batch and microbatch 128, output cap 384, temperature 0.1, seeds 42 and 43. Reasoning and prompt caching were off. Compared with the 4B trial, weight repacking was disabled to reduce RAM use and the request timeout was increased to 120 seconds. A temporary diagnostic copy of the probe logged each reply separately and continued after rejected evidence. No retries were included.

#### Timing and memory

Scan time covers both sweeps including the extra check. Startup excludes checksum verification and depends on filesystem cache state. Token rates are medians of the server's per-request timings. The projection scales scan time by 100,000 / 241, assuming identical passage sizes and output rates. It excludes retries and verification.

| Model | Scan | Startup (s) | Prompt tokens/s | Generated tokens/s | Worker peak RSS (GiB) | Projected 100k words |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Qwen3 30B-A3B Instruct 2507 | 3m 23s | 37.2 | 113.0 | 18.3 | 17.59 | 23.3 h |
| Qwen3.5 35B-A3B | 4m 57s | 1.0 | 96.1 | 13.6 | 20.97 | 34.3 h |
| Gemma 4 26B-A4B IT | 7m 21s | 31.4 | 78.1 | 11.0 | 16.34 | 50.8 h |
| Qwen3.5 27B | 24m 31s | 30.8 | 18.8 | 2.6 | 16.51 | 169.6 h |
| Gemma 4 31B IT | 26m 41s | 37.2 | 16.4 | 2.3 | 18.82 | 184.5 h |

All 360 requests completed without a crash or timeout. Container memory including filesystem cache was sampled every two seconds during the runs and reached 26.85 GiB. Container swap usage peaked at 138.3 MiB. No out-of-memory events were recorded. For the original 17 checks alone, Qwen3 30B took 191 seconds versus about 228 seconds for the earlier 4B model. That comparison is approximate given the runtime changes and the first trial's server-side timing.

#### Evidence quality

Each response was classified as empty, containing only verifiable findings, or rejected by the original evidence rules. The fourth count shows the subset of rejected responses that would pass location checks if Rustaaja resolved unique exact quotes within the supplied window instead of relying on the model's occurrence number. The last column counts sweeps where the dedicated wrong-word check quoted the suspect phrase in the second window, including rejected responses.

| Model | Empty | Verifiable | Rejected | Recoverable | Typo quoted |
| --- | ---: | ---: | ---: | ---: | ---: |
| Qwen3 30B | 67 | 5 | 0 | 0 | 0/2 |
| Qwen3.5 35B | 56 | 11 | 5 | 1 | 0/2 |
| Gemma 4 26B | 34 | 17 | 21 | 21 | 2/2 |
| Qwen3.5 27B | 56 | 3 | 13 | 9 | 2/2 |
| Gemma 4 31B | 68 | 1 | 3 | 3 | 2/2 |

- All six direct typo detections supplied incorrect occurrence numbers. The local unique-match rule could recover 34 of 42 rejected responses overall. Keep rejecting fabricated and ambiguous evidence. A valid location says nothing about grammatical correctness.
- Gemma 4 31B returned just one distinct quote across four nonempty responses, all pointing to the likely typo. Qwen3.5 27B also flagged a valid verb phrase. Gemma 4 26B located the likely typo but raised many unrelated flags. Qwen3.5 35B quoted the passage under a different category. Qwen3 30B missed the typo completely and repeatedly flagged the same unrelated passage.
- For the next experiment, test deterministic filtering and local evidence resolution first. Compare Gemma 4 26B as a candidate finder with Gemma 4 31B as a selective reviewer. Include independently sampled clean and missed passages. A reviewer restricted to Qwen3 30B candidates would never see this error. Even the fastest full scan needs about a threefold reduction in total work for an eight-hour target.
- No changes were made to the book or production code. The scene SHA-256 matched before and after the benchmark. One unlabelled scene cannot establish precision, recall or a default model.

### RTX 3070 trial

The CUDA build of llama.cpp `7b923e6` detected the GeForce RTX 3070 (8 GiB, driver 595.99.02) with both `nvidia-smi` and `llama-server --list-devices`. The same 30 GiB sandbox, scene, two windows, 18 checks, prompts, seeds and CPU settings as the second CPU trial were used. The offline diagnostic probe used a private Unix socket, one model at a time and 72 requests per full scan. No retries. Batch and microbatch were equal. The temporary server wrapper set `--fit on --fit-target 1024 --fit-ctx 2048 --gpu-layers auto` for the automatic trials, overriding the probe's numeric layer argument. Actual placement was confirmed from server logs.

| Model | GPU placement | Batch | Startup | Scan | Prompt / generation tokens per second (median) | Peak worker RSS | Peak used / minimum free VRAM (MiB) | Projected 100k words |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Gemma 4 31B IT Q4_K_M | 16/61 | 128 | 2.8 s | 770.4 s | 48.8 / 2.85 | 17.45 GiB | 7084 / 751 | 88.8 h |
| Gemma 4 26B-A4B IT UD-Q4_K_M | Auto, hybrid | 128 | 38.1 s | 225.8 s | 120.0 / 31.7 | 16.60 GiB | 6741 / 1093 | 26.0 h |
| Qwen3.5 9B Q4_K_M | Auto, 33/33 | 128 | 11.9 s | 25.3 s | 1544.8 / 70.2 | 5.64 GiB | 6582 / 1253 | 2.9 h |
| Qwen3.5 9B Q4_K_M | Auto, 33/33 | 64 | 1.5 s | 27.8 s | 1332.0 / 66.7 | 5.64 GiB | 6496 / 1339 | 3.2 h |

VRAM samples from `nvidia-smi` at one-second intervals include desktop usage (1304–1370 MiB before launch) and can miss brief peaks. Startup varies with filesystem cache. Projections exclude startup, verification and retries. All 288 full-scan requests and four preliminary requests completed without a timeout, truncation or crash. No cgroup OOM events occurred. The scene SHA-256 matched before and after the runs.

- A preliminary 12-layer Gemma 31B run took 65.9 seconds for the four wrong-word requests only, leaving at least 2013 MiB free. At 16 layers, llama.cpp offloaded the output layer and 15 repeating layers. The full scan was 2.08 times as fast as on CPU. With only 751 MiB minimum headroom, higher settings were skipped. The previous rough estimate based on repeating layers alone understated the allocation.
- Gemma 26B was 1.95 times as fast as on CPU. The fitting log reported 27 of 31 layers with tensors spilling to CPU, despite the final 31/31 offload count. Qwen's smaller batch reduced the compute buffer from 26.51 to 13.25 MiB. Changes in desktop usage also affected measured free memory.
- Both Gemma models quoted the likely typo in both dedicated checks but supplied incorrect occurrence numbers. Local unique-quote matching would recover all four rejected Gemma 31B responses and all 24 rejected Gemma 26B responses. Across all passes, this gives two distinct quotes for 31B and 16 for 26B. The hybrid 31B run included one extra unrelated flag compared with CPU.
- Qwen missed the likely typo at both batch sizes. Its speed makes it worth testing on labelled examples, but using it as the sole filter for a larger reviewer would have lost this issue. One unlabelled scene cannot establish accuracy or overnight coverage.

### Optimization experiments

The [A–G comparison](05_OPTIMIZATION.md) tested compact answers, sentence IDs, grouped screening, window sizes and prefix reuse on both Gemma models. The fastest full-scene approach used six groups and sentence IDs. The [chapter 8 trial](05_CHAPTER_08.md) compares longer natural inputs and a clean control. Broader labelled testing remains open before selecting defaults.

### CPU comparison checklist

CPU smoke tests passed for both larger GGUFs under the existing 6 GiB limit. Ran `llama-cli --offline --no-mmproj -m "$GGUF" --no-repack --no-warmup -ngl 0 -t 8 -tb 8 -c 2048 -b 128 -ub 128 --reasoning off --single-turn -n 8 -p "Return the digit 1."` for each separately. Both generated tokens and exited successfully without an out-of-memory event. Qwen returned the digit. Gemma started a code block. These short runs establish CPU execution only. The 18 design entries match the PR-06 checklist.

- [ ] Use a **16 GiB container limit** for the comparison, keeping the eight-CPU quota. Confirm `memory.max` reads `17179869184` before benchmarking. This is a trial budget, independent of the application's minimum requirements.
- [ ] Extend the probe for `wrong-word` and sentence IDs. Match evidence locally and test independent validation of multiple findings. Count requests avoided by deterministic scans. Repeat the 4B baseline with these changes before comparing models.
- [ ] Run Qwen3.5-9B and Gemma 3 12B IT Q4_K_M separately on CPU with zero GPU layers, one slot and 2,048 tokens. Start with `--no-repack` to limit extra weight buffers. Compare batches 128 and 64. Use identical checks, inputs and timing boundaries. Measure whole-container memory, swap activity and worker RSS. Stop under sustained pressure and record incomplete coverage.
- [x] For the larger CPU trial on the 32 GB host, use the five default [downloader](../../../download-models.sh) candidates. Test Qwen3.5 35B-A3B, Gemma 4 26B-A4B IT, Qwen3 30B-A3B Instruct 2507, Qwen3.5 27B and Gemma 4 31B IT one at a time. Record the actual container limit separately from the earlier 16 GiB comparison. Keep the smaller models available as baselines.
- [ ] Compare accuracy and eight-hour coverage including retries and verification. Keep all models optional and defer a default recommendation until measurements are available.

### Verification record

- Ubuntu 24.04, Rust 1.85.0, CMake 3.28.3, Qt 6.4.2, curl 8.5.0. Installed llama-server reports 1.2.0-dev, commit `7b923e6`, CPU only. Its [server interface](https://github.com/ggml-org/llama.cpp/blob/v1.2.0/tools/server/README.md) is the trial target. The actual executable accepted the launch options and rejected a deliberately invalid GGUF header. Missing runtime and model inputs failed explicitly. These initial checks preceded the real trial.
- After the first offline attempt stopped at missing `toml_writer`, the author authorized `cargo fetch --locked`. The workspace lockfile stayed unchanged. All subsequent tests used `CARGO_NET_OFFLINE=true`. The author subsequently supplied local models.
- Ran the two `./test.sh` configurations above with separate build directories, CPU-only llama.cpp excluded from PATH and no valid model. The default build passed 97 Rust tests and all 12 CTest checks, including the extracted release package. The enabled build passed 103 Rust tests and all 12 CTest checks. Six extra tests covered evidence, repeated scoring, missing components, fresh requests, worker failures and cleanup. The ignored helper runs explicitly as a child process.
- Compared `cargo tree --locked --offline` with and without `--features local-proofreading`. The graphs matched. Only the enabled build produced the developer example. Both release archives listed the same eight files. Neither shipped the probe or a model. Inspection with `ldd` found no llama.cpp, GGML or GPU library dependency in either package.
- Both configurations passed `cargo clippy --locked --offline --workspace --all-targets -- -D warnings` with their respective features. Formatting, shell syntax and whitespace checks passed.

### Original PR-06 proposals

The [first implementation](06_PROOFREAD_CLI.md) adopts the benchmarked single sweep. Its [user guide](../../../docs/proofreading.md) describes the supported subset of these proposals.

1. Keep the feature off by default. Compile `rustaaja-cli proofread` only with the feature. Use `proofread --capabilities` to return a versioned JSON object without opening a project or starting a worker. An enabled GUI should hide unsupported actions for an ordinary CLI or an unknown capability version. No change to existing protocol envelopes.
2. Use machine-local `$XDG_CONFIG_HOME/rustaaja/proofreading.toml` with the usual home fallback. Require absolute `server` and `model` paths. Allow trusted command-line overrides, CPU fallback, GPU layers, context, batch, deadlines and pass-specific models. Never take executable paths from a book. Start with the tested command-line dialect and the provisional probe budgets above. Defer a model size or minimum hardware recommendation until measured.
3. Offer `proofread --pass ID`, `--overnight`, `--resume RUN_ID` and `--status RUN_ID` with the [proposed manuscript scope](../../PROOFREADING.md#proposed-cli-workflow). Default overnight budget eight hours, one complete sweep before any optional second reader, reserved verification time and at most two retries per failed unit. Stop on repeated systemic failures with a resumable state.
4. Store private run state beneath `$XDG_STATE_HOME/rustaaja/proofreading/` with the usual home fallback. Use atomic versioned JSON checkpoints and a versioned JSON report plus human-readable summary. Include coverage, elapsed time, recovery events, revision-bound locations, short evidence and reasons. Omit full passages and prompts. Keep compiler diagnostics independent.
5. On cancellation stop scheduling, terminate the owned child, preserve committed work and publish remaining coverage. Proposed exit codes are 0 for complete even with findings, 1 for failed, 2 for usage, 3 for partial and 130 for interruption. Read the report status before presenting success.
