# Proofreading on Linux

All modes inspect **saved text**. They make no edits and have no effect on validation or exports. The GUI spelling checker works independently.

## Deterministic checks

Every build supports these commands. Run them in a book directory or put `--project PATH` before `proofread`.

```sh
rustaaja-cli proofread --deterministic
rustaaja-cli proofread --deterministic --chapter manuscript/part-one/chapter-08
rustaaja-cli --project /path/to/project proofread --deterministic --json
```

The check uses no model, GPU, worker, settings file or run directory. It supports the same scene selectors as the model checks below. Model options cannot be combined with `--deterministic`.

| Rule | What it flags |
| --- | --- |
| `repeated-article` | Adjacent repetitions of *a*, *an* or *the*, ignoring case |
| `repeated-word` | Other words repeated across whitespace. Grammatical repeats like *had had*, emphasis and possible stutters are for review. Punctuation and hyphens interrupt a repeat. |
| `possessive-style` | Always flag an extra *s* after the apostrophe in capitalized names ending in *s*. Both *Aurochs’* and *Aurochs'* follow the house style. |
| `repeated-punctuation` | Repeated commas, semicolons or colons, or exactly two periods. Ellipses, repeated exclamation marks and question marks are allowed. |
| `quotation-balance` | Unpaired English single or double quotes within each scene. The scanner recognizes nested quotes, common apostrophes and dialogue continued by repeating the opener at the next paragraph. |

`likely` marks probable mechanical errors. `review` means the intended wording or punctuation depends on context. Capitalization alone cannot establish that a word is a name. The possessive check compares written endings and cannot infer missing apostrophes. Quotation boundaries, especially single quotes near possessives, can be ambiguous.

Use `--json` for one version 1 object on stdout. It reports `mode`, `status`, the fixed `possessive_style` (`apostrophe-only`), counts for `checked`, `total` and `findings`, and a `scenes` array. Each scene includes its path, registration flag, revision, error and ordered findings. Findings include the rule, confidence, visible quote, one-based line and Unicode column, and zero-based UTF-8 byte offsets with an exclusive end. The source range may cross inline tags. No report is saved automatically.

A complete scan exits 0 even with findings. Invalid usage or setup exits 2. Unreadable, malformed or changed scenes produce a partial report and exit 3. Check coverage before interpreting an empty report.

## Optional model checks

Model results can include false alarms and miss errors. Review the original text at each reported location.

The existing `local-proofreading` Cargo feature or `RUSTAAJA_LOCAL_PROOFREADING=ON` CMake option enables both model choices and the saved report reader. No model or Codex account is needed to build. The default model path stays offline.

### Online Codex

Install the [Codex CLI](https://developers.openai.com/codex/cli/) separately on PATH and sign in with `codex login`. Use a trusted installation outside the book. Rustaaja starts [noninteractive sessions](https://developers.openai.com/codex/noninteractive/) with the OpenAI provider and existing Codex authentication. It ignores user configuration and uses the CLI's default online model unless you pass `--codex-model NAME`. No local model or GPU is needed.

**Every invocation with `--codex` except a dry run authorizes online processing.** Excerpts leave your machine and consume account usage. Without selectors this includes disabled scenes and unregistered drafts. Preview the scope first. These examples assume you are in a book directory.

```sh
rustaaja-cli proofread --codex --active-only --dry-run
rustaaja-cli proofread --codex --scene manuscript/part-one/chapter-one/scene-one.txt --max-requests 5
rustaaja-cli proofread --codex --active-only --overnight --max-requests 300
rustaaja-cli proofread --codex --active-only --overnight --resume RUN_ID --max-requests 100
```

- A dry run counts windows locally without invoking Codex or creating a report. A normal run defaults to **one** Codex invocation. Raise the limit to cover more windows. Online overnight runs require an explicit limit and default to 12 hours. Override with `--budget-seconds`. Each resume grants a fresh limit. The limit counts CLI launches, not tokens, internal requests or cost.
- Each fresh session checks one window of roughly 500 words for all 18 checks together, or a single `--pass`. Windows stay within one file and are further bounded to 128 sentences and 8192 UTF-8 bytes of visible text. Online overnight mode makes one direct pass. The two-reader procedure below applies to llama.cpp.
- Rustaaja sends visible sentences, per-window IDs, check instructions and matching spelling hints. It omits project paths, markup, assets, previous findings and unrelated dictionary entries. Codex may include its own instructions and machine context. Rustaaja requests an ephemeral read-only session in an empty directory, disables common tools, and rejects unexpected activity in the result. These controls do not guarantee isolation or remote deletion. Use only material you are authorized to send.
- A failed call, unexpected event, invalid quote or five-minute timeout stops the run. Checkpointed progress remains available in **Project → Proofreading**. On a resumable interruption the CLI prints a copyable command at the end of stderr, including when Codex exits because usage is exhausted. Run it in the same environment after the problem clears. It repeats the selection, mode, check, model and limits with a fresh allowance. A resumed run starts at the first unfinished window. The report records cumulative attempted launches in `codex.attempts`. There is no automatic switch between providers.

### Offline llama.cpp

From the repository root, build the CLI with the optional feature. Provide a trusted local llama.cpp `llama-server` executable, a GGUF model and `/usr/bin/curl` with Unix socket support. Rustaaja uses the server's embedded chat template, tokenizer and grammar support. The tested llama.cpp revision is `7b923e6`. No running server or Ollama installation is needed.

```sh
cargo build --release --locked --features local-proofreading --bin rustaaja-cli
cli="$PWD/target/release/rustaaja-cli"
"$cli" proofread --capabilities
"$cli" --project examples/wanderers-journal-2 proofread \
  --chapter manuscript/part-one/chapter-08 \
  --model "$PWD/models/gemma-4-31B-it-Q4_K_M.gguf" --gpu-layers 16
```

If needed, [download the tested model](../download-models.sh) separately with `./download-models.sh gemma31b` (18.32 GB). The command never downloads models. Use `--server /absolute/path/to/llama-server` if it is installed outside `/usr/local/bin`. For CPU inference use `--gpu-layers 0`. Sixteen layers is the trial setting on an RTX 3070 with 8 GB VRAM and a 30 GiB container memory limit. The remaining layers use system RAM. Reduce offload if other applications need the GPU.

For a combined GUI and CLI package, use `./build.sh -DRUSTAAJA_LOCAL_PROOFREADING=ON` and run `target/build/package/rustaaja/bin/rustaaja-cli`. The package contains neither the model nor llama.cpp. Use `-DRUSTAAJA_LOCAL_PROOFREADING=OFF` to turn the option off again in the same CMake build directory.

## Select text and checks

- Without a selector, scan all regular `.txt` files under `manuscript/`, including disabled scenes and unregistered drafts. Registered scenes come first in book order. Symlinks are never followed.
- Use `--active-only` for enabled registered scenes. Add `--backmatter` or `--dedication` to include those sources.
- Repeat `--scene manuscript/part-one/chapter-08/scene-01.txt` to select individual files or repeat `--chapter manuscript/part-one/chapter-08` for chapters. Paths are relative to the book root. Use one selector kind per invocation. Back matter and dedication still require their inclusion flags.
- The default llama.cpp sweep covers [18 checks](../architecture/PROOFREADING.md#check-catalogue) in six groups. Use `--pass missing-be` to focus on one check. List IDs with `proofread --capabilities`. The possessive style prompt assumes an apostrophe alone after names ending in *s*. Treat this convention as a review preference.

Local screening uses balanced windows of roughly 500 words. The CLI rereads each scene for every group, hides formatting tags and skips image directives. A fresh request reviews each flagged paragraph with nearby context. It can return **one** short quote per paragraph or clear the flag. A quote must match exactly once within the flagged sentences of the target paragraph. Quotes from unflagged sentences or across sentence boundaries are rejected. If the quote fails this check, the verifier gets one more attempt without neighboring text. Oversized screening windows are split. A flagged paragraph that cannot fit verification or still lacks unique evidence remains unresolved.

### Dialogue and project vocabulary

Run `rustaaja-cli proofread --deterministic` for quotation balance. It follows dialogue across sentences and paragraphs within a scene. Both model prompts leave quotation balance to this separate check. The local llama.cpp punctuation pass checks commas, sentence stops and clause separators.

Codex checks only clear mechanical errors such as broken hyphen spacing, accidental repeated marks, missing sentence stops and dialogue punctuation or capitalization. It skips comma preferences, including after introductory phrases and around relative clauses. This changes what Codex is asked to report. All returned findings still appear in review.

Use [**Learn word** or **Learn name**](../gui/README.md#spelling) in the editor to teach Rustaaja a project spelling. Both model modes read the saved one-word-per-line list from `.rustaaja-gui/dictionary.txt` at startup. Temporary ignores and system dictionaries are excluded. The initial scan sees the original passage. When reviewing a flagged sentence or paragraph, the verifier receives up to eight matching spellings from that passage as hints, subject to a 128-byte word budget and the model context limit. It can still flag repeated words, incorrect possessives and other issues involving a learned name. A spelling alone cannot establish whether a place name takes an article.

The list is optional. If it is unavailable the CLI can still check the text. If hints would displace context, the CLI retries the fit check without them. The dictionary itself is never written to the report. An evidence quote can still contain a learned word.

## Save local model settings on this machine

Use `$XDG_CONFIG_HOME/rustaaja/proofreading.toml` (normally `~/.config/rustaaja/proofreading.toml`). Use absolute paths outside the book. Command-line options override the corresponding settings. With only one model configured, the same loaded model handles screening and verification with fresh contexts.

```toml
server = "/usr/local/bin/llama-server"
model = "/absolute/path/to/models/gemma-4-31B-it-Q4_K_M.gguf"
gpu_layers = 16
```

For faster screening, replace the model and layer settings above with the following. The CLI unloads the first worker before starting the second. This configuration traded a little precision for speed in [the chapter 8 experiment](../architecture/tasks/proofreading/05_CHAPTER_08.md).

```toml
model = "/absolute/path/to/models/gemma-4-26B-A4B-it-UD-Q4_K_M.gguf"
gpu_layers = "auto"
verifier_model = "/absolute/path/to/models/gemma-4-31B-it-Q4_K_M.gguf"
verifier_gpu_layers = 16
```

## Overnight mode

This section describes offline llama.cpp runs. For online limits see [Online Codex](#online-codex).

Use the model-enabled CLI with the settings above. The command starts immediately. The default budget is 12 hours. Save your changes first. From the book directory, run

```sh
rustaaja-cli proofread --overnight
```

To select another project and limit the run to two hours, use

```sh
rustaaja-cli --project /path/to/project proofread --overnight --budget-seconds 7200
```

The same `--scene`, `--chapter`, `--active-only`, `--backmatter`, `--dedication`, `--pass` and model options work here. Set `overnight_seconds = 28800` in the machine settings for an eight-hour run instead of the default 43,200 seconds. The command-line budget takes precedence. The supported range is 1–604800 seconds. The time limit applies to inference and scheduling. Final source checks and writing the report can take additional time.

1. The CLI inventories saved scenes and prints a run ID and report path. A known repetition and a clean control test the worker before use and periodically thereafter. After the first completed check, the scan ETA updates using the average time per check.
2. The first reader rotates through scenes and check groups. It can spend up to 75% of the budget on screening. The remaining time is available for verification. A separate verifier reads each flagged sentence with nearby context. It may clear the flag or return several exact quotes. The CLI rejects evidence that cannot be uniquely located in the target sentence.
3. If mandatory work finishes early, a second reader scans again using a different seed and reverse inspection prompt. It also checks passages cleared by the first reader. It receives no earlier decisions. The CLI spends at most 70% of the remaining time on repeat screening and reviews new candidates in batches of up to 12 windows. It stops after a batch adds no new verified findings, after one repeat per window or when time runs short. A complete report requires the first sweep and verification. The optional reading may be shorter.
4. The report separates verified candidates and uncertain results. A verified quote establishes a source location. The author decides whether the wording needs attention. Inspect coverage, errors and pending reviews first. Zero findings in an incomplete run never establish a clean manuscript.

Only one model runs at a time. On a worker failure the CLI retries with a smaller batch, then reduces GPU offload. Add `--cpu-fallback` to allow a CPU-only retry instead. Make sure the model fits in system RAM before enabling this. A request gets at most two retries. The supervisor stops after six worker failures across the run. Exhausted requests stay visible as gaps. After correcting a persistent failure, start a new run to reset these limits.

### Reading overnight progress

```text
Scan 12.5% (150/1200)  |  ETA 4h 48m  |  agreement & tense  |  chunk 2/7  |  manuscript/part-one/chapter-01/scene-02.txt
Verify 3/10 sentences done  |  manuscript/part-one/chapter-01/scene-02.txt
Optional reread  4 done  |  punctuation  |  chunk 1/5  |  manuscript/synopsis/to-rob-a-god/recap.txt
```

**Scan** counts completed checks across the selected files before starting the displayed task. Each check group applied to one chunk counts once. By default six groups check each chunk. With `--pass`, only the named check runs. A chunk is a section of a scene, typically about 500 words. The CLI rotates between scenes, so several consecutive lines can show chunk 1.

**100%** means the required scan finished. The percentage measures coverage, not elapsed time. **Verify** counts reviewed sentences among those flagged so far. **Optional reread** counts completed extra checks. The number of extra checks depends on time and findings. Progress goes to stderr, leaving `--json` output on stdout.

### Check the morning report

```sh
rustaaja-cli proofread --status RUN_ID
rustaaja-cli proofread --status RUN_ID --json
rustaaja-cli proofread --overnight --resume RUN_ID
```

Replace `RUN_ID` with the printed ID. Repeat the same selection, model and check options on resume, including `--overnight`. Each invocation gets a fresh time budget. A changed scene loses its old findings and can be requeued once. A continually changing scene is marked unstable. A changed selection, markup configuration, learned vocabulary or model installation requires a fresh run.

Ctrl+C or SIGTERM stops the owned worker, saves progress and exits 130. After a forced stop, resume from the last saved checkpoint. Only one writer can hold the run lock. The report records completed windows per check, sentence reviews, repeat yield, retries, memory observations and unresolved requests. The stored reason describes the check. It contains no suggested rewrite.

For a Linux desktop with a user systemd session, the following optional command keeps the process independent of the terminal. Use absolute paths and configure the model first. Check the user journal for the run ID. The session must stay active and the computer must stay awake. A reboot or host failure requires an explicit resume.

```sh
systemd-run --user --unit=rustaaja-proofread --collect \
  /absolute/path/to/rustaaja-cli --project /path/to/book proofread --overnight
journalctl --user -u rustaaja-proofread
```

## Inspect or resume a model run

The CLI prints a run ID and a report path to stderr before starting the worker. Use `--json` for a single JSON report on stdout. The separate compiler NDJSON protocol does not carry proofreading results.

```sh
# With the machine settings above, from the book root
rustaaja-cli proofread --active-only
rustaaja-cli proofread --status RUN_ID
rustaaja-cli proofread --status RUN_ID --json
rustaaja-cli proofread --active-only --resume RUN_ID
```

Replace `RUN_ID` with the printed ID. To resume, repeat the original selection, check and model options. In ordinary single-sweep mode the CLI checkpoints after each screening window and verified or unresolved paragraph. It retries one failed worker request in a fresh process per invocation. An interrupted request may be repeated. A changed selection, source revision, markup configuration or model installation requires a fresh run. After a change to the model prompts or learned vocabulary, start a new run to avoid mixing verdicts. You can still read earlier reports with `--status`. The status command reads the last checkpoint without running inference.

A completed sweep exits 0 even with findings. A worker failure before screening exits 1. Invalid arguments or setup errors exit 2. A partial run exits 3. Inspect the report for remaining work. An empty list of quotes in a partial run says nothing about unexamined text. A successful status lookup only means the report was readable.

Reports live under `$XDG_STATE_HOME/rustaaja/proofreading/RUN_ID/report.json` (normally `~/.local/state/rustaaja/proofreading/`). They contain private file paths, short evidence, source revisions, progress and settings. Delete the run directory when no longer needed. Each finding uses a one-based line and Unicode column and a zero-based, end-exclusive UTF-8 byte range in the original file. A range can cross markup tags. Paragraph and screening group indices in JSON are zero-based. Screening groups identify what triggered review. They do not establish the diagnosis.

## Review saved runs

Use [Project → Proofreading…](../gui/README.md#review-saved-proofreading-runs) in the desktop app or run the following from the book root with a local-proofreading build. Neither needs a model or server to review results. Deterministic checks do not create saved runs.

```sh
rustaaja-cli proofread review list
rustaaja-cli proofread review list --all
rustaaja-cli proofread review show RUN_ID
rustaaja-cli proofread review --report /path/to/RUN_ID/report.json show
```

Automatic discovery uses the current user's state directory and the book's canonical path. The directory you started the CLI in does not determine where it saves reports. Use `--report` before `show` to open a specific file outside the book, including a report from a container. This leaves the original association intact. In a run folder named after the report's ID, the same option works with `classify`, `resolve` and `reopen`. A loose copy of `report.json` opens read-only. Deletion and reassociation require local discovery.

These commands print one version 1 JSON object. The list contains summaries without evidence. It includes older, unlinked runs when at least one path and source revision match. Use `--all` for other projects, moved books and unreadable reports. New reports identify the project by a digest of its canonical root path. For a moved book or older run, `proofread review associate RUN_ID TOKEN` replaces its project link. Verify the match count and ID first.

`show` includes all findings, the `open` and `total` counts, coverage and pending work. Each finding has a zero-based `index`, a `resolved` flag and a nullable `decision`. A resolved finding with no decision was reviewed before labels were introduced. An open finding has `resolved: false`.

```sh
rustaaja-cli proofread review classify RUN_ID TOKEN INDEX DECISION
rustaaja-cli proofread review resolve RUN_ID TOKEN INDEX
rustaaja-cli proofread review reopen RUN_ID TOKEN INDEX
```

Choose `correct` for a real error, `false-positive` for an incorrect diagnosis or `intentional` for a deliberate irregularity. Classifying again replaces that occurrence's decision. The `open` count tracks unreviewed findings. The existing `resolved` flag records whether a decision has been made.

Use `resolve` after handling a confirmed issue. It requires `decision: "correct"` and sets `addressed: true` without changing the decision. These additional actions are CLI-only. The GUI counts all classified findings as resolved and its **Correct findings only** filter includes every `correct` finding. Use `reopen` to clear the addressed flag. Reopening an issue that is already pending clears its decision. Reclassifying also resets `addressed`.

Use the latest `token` for that run from the list or detail response. Refresh after a change. The CLI rejects stale requests. Active runs are read-only.

The private `review.json` beside `report.json` stores the link and resolved occurrences, including their evidence. Resuming a scan uses the original checkpoint. The CLI's `--status` continues to show the original findings. **Permanent deletion** with `proofread review delete RUN_ID TOKEN` removes the entire linked run directory, including additional files. The CLI does not prompt.

## Compare verifiers on saved findings

In a build with local proofreading, use this experiment to measure what a second reviewer would discard. Classify the original findings first. Use a copy of the book from the time of the scan if you have already made corrections. The experiment reads saved files only and never screens the manuscript again.

```sh
rustaaja-cli proofread --reverify RUN_ID
rustaaja-cli --project /path/to/original-book proofread --reverify /path/to/RUN_ID/report.json
rustaaja-cli proofread --reverify RUN_ID --resume EXPERIMENT_ID
```

Use a linked run ID or explicitly select an idle report outside the project. The explicit path also works for a book copy. Keep the report and its `review.json` together in the original run ID directory to include your decisions. A loose report has no labels. The verifier uses the configured verifier model and GPU settings, falling back to the main model settings. Override them with `--verifier-model /absolute/path/to/model.gguf` and `--verifier-gpu-layers 0` for CPU inference.

The CLI tests a generic prompt and a check-specific prompt on each finding, including uncertain and addressed ones. Each request gets the same flagged passage and nearby context, without review decisions. The baseline keeps everything. The experiment neither hides findings nor changes the book, scan or review state. It cannot measure errors missed by screening.

The CLI prints a separate experiment ID and saves private results in `$XDG_STATE_HOME/rustaaja/reverification/EXPERIMENT_ID/experiment.json` (normally under `~/.local/state`). This file contains excerpts. Each new invocation creates a separate experiment unless you give its ID to `--resume`. Repeat the original model and report options. Ctrl+C saves progress. Resume requires the same source inputs, checkpoint and worker settings. Resuming a completed experiment recalculates the comparison using the current labels without calling the model again.

Use `--json` for the full result. Under `comparison`, each of `baseline`, `generic` and `specific` has the following fields.

- `overall` and `checks` give counts for correct, false-positive, intentional and undecided findings. The retention percentage is unknown when no genuine findings were judged.
- `paired` limits the comparison to findings both prompts judged successfully.
- `lost` lists each genuine finding the reviewer would dismiss, with location, evidence and reason. Check these before considering any reduction in false positives.

Changed, missing or ambiguous evidence and oversized requests are skipped. Invalid answers count as failures. Neither counts as a successful decision. The baseline includes every finding. Experiment files are independent of saved runs and remain on disk when you delete a scan.

For example, list the genuine findings the check-specific reviewer would have lost. Substitute the printed experiment path.

```sh
jq -r '.comparison.specific.lost[] |
  "\(.occurrence.path):\(.line):\(.column)  \(.occurrence.check)  \(.reason)"' experiment.json
```
