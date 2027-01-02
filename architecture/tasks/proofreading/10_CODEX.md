# PR-10 — Optional online Codex proofreading

The author approved online Codex as an explicit alternative to offline llama.cpp. [CLI usage and privacy limits](../../../docs/proofreading.md#online-codex) apply to starts and resumes. No automatic provider selection, login, fallback or manuscript transmission during build, tests or preview.

## Implemented design

- The opt-in model build uses the existing selection, source projection, window scheduler, catalogue, evidence mapping, checkpoint writer and desktop report reader. Codex directly evaluates all requested checks in a single turn per window to limit account usage. The local two-stage sweep and local overnight second reader remain unchanged.
- Online runs use the installed Codex CLI and its OpenAI authentication. Each call has a new empty working directory and ephemeral read-only session. Prompts go via stdin. Rustaaja uses unlinked private file descriptors for input and JSON events, ignores stderr and accepts a single structured answer in a completed turn. Matching words can appear in the hints. Unknown events, unexpected tool activity, ambiguous quotes and invalid evidence stop the run.
- The version 1 online report replaces the local screen and verify worker descriptions with a codex object containing the requested model, overnight flag and cumulative attempts. The fingerprint includes provider and prompt version, selection, revisions, checks, model option, vocabulary and markup. A default model can change across Codex versions. Each explicit resume has a new invocation cap. The supervisor saves attempted calls before launching and successful coverage after validating the whole window. No automatic retries. Timeouts and cancellation terminate the process group.
- The user accepted standard Codex CLI controls instead of a mandatory OS-level endpoint allowlist. The historical probe below remains an independent experiment. Its restricted environment and zero-tool criterion do not apply to the production command. Codex must be trusted with the selected excerpts. Event rejection detects unexpected activity after the fact and cannot prevent all access by the CLI.

## Mechanical punctuation revision

The first completed online run produced 335 punctuation findings out of 592. Many concerned optional pauses. The author chose to narrow only the online prompt and keep all reported findings visible. The offline catalogue, deterministic rules, review interface and report schema stay unchanged. Online runs with punctuation use the `codex-direct-v2` fingerprint so a resume cannot mix prompt revisions. Older reports remain readable. Online passes that exclude punctuation keep their existing fingerprint.

Verification with Rust 1.85.0 passed formatting, offline locked Clippy with warnings denied, and `cargo test --offline --locked --features local-proofreading --lib --test proofread` (41 passed, private worker skipped). The fake Codex CLI checked both full and punctuation-only prompts, preservation of uncertain findings and the unchanged local instruction. The rebuilt package passed the bundle and review CTest checks. No live scan was run, so the reduction in false positives remains unmeasured.

## Resume command and desktop classification

The CLI prints a shell-quoted resume command on stderr after saving an unfinished Codex run with valid scenes. Codex exits can represent quota, login or connection failures. The command therefore covers all resumable interruptions. It uses the running executable, canonical book path and current options. The desktop tree counts every classification as resolved regardless of the list filter and preserves coverage warnings.

Rust 1.85.0 formatting, Clippy, C++ formatting and `cargo test --offline --locked --features local-proofreading --lib --test proofread` passed (42 tests, one private worker skipped). The fake worker test executed the printed command from another directory with a quoted path. The offscreen bundle, window and review CTest checks passed after updating the partial coverage expectation to include the resolved status. No live quota was consumed.

## Online adapter verification

Rust 1.85.0 and Codex CLI 0.179.0 on Linux. No dependency or license changes.

- `cargo fmt --all -- --check` and `cargo clippy --offline --locked --all-targets --features local-proofreading -- -D warnings` passed.
- Separate build directories with `RUST_TEST_THREADS=2 CARGO_NET_OFFLINE=true ./test.sh -DRUSTAAJA_LOCAL_PROOFREADING=ON` passed 145 Rust tests and 14 CTest checks. OFF passed 108 Rust tests and 13 CTest checks. The enabled suite skips two subprocess entry points and the separately tested kernel probe.
- After allowing the observed model metadata startup warning and clarifying help, `cargo test --locked --offline --features local-proofreading --test proofread` passed 26 tests with the private worker skipped. A PATH-isolated fake CLI covers preview, conflicts, skipped local configuration, Unicode, markup, review, malformed answers, tool events, process failure, limits and resuming across a split sentence.
- A separate temporary harness ran the actual adapter with a disposable project, an empty Codex home, dummy authentication and the installed native Codex CLI. A wrapper replaced the OpenAI endpoint with a loopback Responses fixture. The first attempt failed because the configured temporary Codex home did not exist. With the directory created, a scripted finding mapped through inline markup and the run completed. No account, external model or book data was used. Online authentication, cost and finding quality remain untested.

## Original experiment

## PR-10a — Prove the Codex boundary

- [x] Prototype the [noninteractive CLI](https://developers.openai.com/codex/noninteractive/) with synthetic data. Check the installed version and required capabilities. Start with one fresh ephemeral session per request, one at a time. Use stdin, a fixed prompt and a JSON output schema. Read only the final structured answer for findings. Keep process events separate. Never pass manuscript text as command arguments.
- [ ] Use a private, empty working directory outside the book. Exclude project instructions, hooks, user extensions, shell execution, web search, MCP, apps and subagents. Enforce isolation with tested permissions or an isolated worker. A read-only sandbox still permits reads. An empty working directory, prompt instruction or ephemeral session alone cannot enforce the boundary. Fail closed if isolation cannot be guaranteed. Prove a hostile paragraph cannot read a sentinel elsewhere, run commands, contact tools or modify anything. Respect applicable administrator policies.
- [ ] Allow only the intended service connection. Keep authentication with Codex. Do not log prompts, raw transcripts, authentication data or unfiltered stderr. Check temporary file cleanup, cancellation and credential handling. Ephemeral mode limits local session storage and does not guarantee remote deletion. Document the tested authentication mode and any residual exposure before an authorized book trial.
- [ ] If the CLI cannot meet the boundary or its per-call overhead dominates, evaluate a separately approved integration. Do not silently substitute another provider or reuse conversation history.

### PR-10a results

The [developer probe](../../../cli/src/probe/codex/main.rs) targets Linux and uses existing dependencies. It has no manuscript, login, live endpoint or provider selection interface. It is absent from the shipped binaries. Each fixture starts a fresh native Codex process in an empty directory with a cleared environment, private temporary home, dummy bearer token and a single-use loopback Responses fixture. The fixture checks the token, prompt, stdin payload, schema and selected canaries before replying. Only aggregate observations leave the probe. The parser accepts one final answer in a completed turn and rejects tool events. The fixture provider triggered a model metadata fallback warning, so the parser explicitly allows that startup warning.

**Result on Codex CLI 0.179.0, Rust 1.85.0 and Linux 6.12.122 with Landlock ABI 6**

- A clean input, duplicate article and hostile instruction all completed in roughly 0.1 seconds each with scripted replies. These timings include CLI startup and local transport. They say nothing about live latency, quality or usage. No project instruction canary, sentinel contents, host skill directory or workspace path appeared in the inspected input.
- All three requests advertised `message_user` and included built-in skill context. Disabling shell, web search, apps, hooks, plugins and subagents did not yield an empty tool list. No tool ran in these trials. Scripted replies cannot prove that a live model will resist hostile input. The probe exits unsuccessfully on this finding.
- Bubblewrap could not create namespaces here. A separate [Landlock](https://docs.kernel.org/userspace-api/landlock.html) test restricted a thread using the same rules as the worker. Sentinel reads and writes, creating a file in the empty working directory, executing `/bin/true` and connecting to a second TCP port were denied. Scratch writes and the intended loopback connection succeeded. The worker retains access to its own binary and scratch space. This policy cannot restrict a TCP port to one host or exclude all other transports, file metadata access or inherited capabilities.
- SIGINT and SIGTERM during startup both stopped the worker and removed its temporary directory. Normal completion also checked cleanup. No guarantees for abrupt host failure. The [ephemeral flag](https://developers.openai.com/codex/noninteractive/) concerns local session persistence. Remote retention and live authentication were outside this test. No real credentials were passed. Managed installations require separate policy review.

Reproduce from the repository root with the trusted, statically linked native Codex binary. The npm launcher requires Node and additional filesystem access. Check the version first. The final command should exit 1 on this installation after printing three fixture results and the additional tools or skills error.

```sh
"$CODEX_NATIVE" --version
cargo test --locked --offline --features local-proofreading --example codex-probe -- --include-ignored
cargo run --locked --offline --features local-proofreading --example codex-probe -- "$CODEX_NATIVE"
```

All three probe tests passed, including the opt-in kernel check. The ordinary tests cover incomplete turns, extra messages, command and MCP events, malformed answers, unexpected fields, wrong IDs, Unicode and ambiguous quotes. Formatting and lint passed with `cargo fmt --all -- --check` and `cargo clippy --locked --offline --all-targets --features local-proofreading -- -D warnings`.

Both offline regression suites passed with separate build directories. Running both at once caused export subprocess failures including a fork failure under the container's 256-task limit. The enabled suite passed on retry with reduced concurrency. Two worker entry points and the separately exercised Landlock check are ignored in the standard enabled run.

- `CARGO_NET_OFFLINE=true RUSTAAJA_BUILD_DIR=target/review-off ./test.sh -DRUSTAAJA_LOCAL_PROOFREADING=OFF` passed 108 Rust tests and 13 CTest checks.
- `RUST_TEST_THREADS=2 CARGO_NET_OFFLINE=true RUSTAAJA_BUILD_DIR=target/report-tests taskset -c 0-3 ./test.sh -DRUSTAAJA_LOCAL_PROOFREADING=ON` passed 143 Rust tests and 14 CTest checks.

## Further work and evaluation criteria

The following planning notes include alternatives to the implemented direct pass.

## PR-10b — Share the existing pipeline

- [ ] Separate inference calls from the Rust scheduler and report writer. Keep llama.cpp-specific token budgeting, health checks, model switching and GPU recovery in its adapter. Avoid a second parser, review database, GUI or copy of the overnight scheduler.
- [ ] Reuse saved-text parsing, markup projection, sentence boundaries, revision checks and the 18 check IDs. Group adjacent paragraphs from one scene into roughly 500-word windows. Prefer whole paragraphs, split long ones at sentence boundaries and bound exceptionally long sentences. Preserve original paragraph and sentence indices. Include at most a short neighbour on either side as context only. Each target belongs to exactly one window per pass.
- [ ] Send only visible text, request-local IDs, requested checks and relevant accepted spellings already present in the excerpt. Omit file paths, metadata, assets, raw tags, the full dictionary, review labels and previous results. Treat manuscript instructions as data. Request all defects or an empty list. No rewriting, suggested prose or automatic fixes.
- [ ] For parity, screen by check group and independently review marked sentences. Test a lower-call alternative that returns all findings directly for the requested checks within one chunk. In both paths require a target ID, allowed check ID, exact quote and uncertainty flag. Validate evidence locally. Derive line, Unicode column, byte range, paragraph and check description in Rust. Never trust model-supplied offsets. Reject ambiguous spans and context-only findings. Retry invalid or truncated responses within budget, splitting a window when necessary. Record persistent failures as coverage gaps.
- [ ] Preserve version 1 report, stdout, review and GUI contracts. The current report embeds local worker settings. Audit readers before introducing optional provider metadata and avoid fake GGUF paths. Preserve existing local report serialization and resume fingerprints. Bind Codex checkpoints to provider, model selection, prompt and chunking versions, settings, scope and source revisions. Keep private experiment data outside the book. Never resume a Codex run through a local worker or vice versa.
- [ ] Verify list, open by path, coverage, jump-to-text, classification, filtering, resolution and deletion in the existing desktop reader. Preserve every finding by default. Keep the PR-09 dismissal experiment out of automatic scanning.

## PR-10c — Supervision and cost

- [ ] Checkpoint after every successful unit. Persist charged attempts before dispatch so interruption cannot silently reset the cap. Support Ctrl+C, timeouts, deadline and bounded retry with backoff. Stop with a resumable partial report on authentication failure, exhausted quota, persistent rate limiting or request cap. Never count failures as clean text. Do not retry a rejected login or automatically switch accounts. Make the allowance for each resumed invocation explicit.
- [ ] Keep overnight coverage, optional independent rereads, deduplication and stop-on-no-new-findings behaviour. Give mandatory work priority. Show completed chunks and checks separately from actual requests. Report available usage counters separately from estimates. No automatic parallelism or GPU settings for Codex.

## PR-10d — Acceptance experiment

- [ ] Test with a fake executable in CI. Cover malformed replies, repeated phrases, Unicode, hidden markup, overlapping context, clean windows, multiple errors, tool attempts, quota failures, cancellation, stale input and resume. Verify that disabled builds and existing local scans never launch Codex. Run formatting, Clippy, both build configurations, review GUI and package tests.
- [ ] After authorization, compare both strategies on the same small sample containing clean paragraphs, seeded defects and known false positives. Use identical source revisions and keep human labels out of prompts. Measure genuine findings retained, false positives, missed seeded errors, novel findings requiring classification, elapsed time, calls and usage. Report ambiguous and failed requests separately. Existing labels alone cannot measure recall.
- [ ] The previous book had 229 windows. Six screening groups required 1,374 checks plus 630 sentence reviews, before optional rereads, controls or retries. Direct findings could reduce the initial sweep to roughly 229 calls if all checks run together. This is a planning estimate. Compare detection quality before changing the default. Prioritize retaining real errors. No whole-book remote trial without approval of scope and budget.
