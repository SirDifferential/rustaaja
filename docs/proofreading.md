# Local proofreading on Linux

This optional CLI command looks for possible errors in **saved text**. It makes no edits, gives no rewrites and has no effect on validation or exports. The GUI spelling checker works independently. Model results can include false alarms and miss errors. Review the original text at each reported location.

## Run one chapter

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
- The default sweep covers [18 checks](../architecture/PROOFREADING.md#check-catalogue) in six groups. Use `--pass missing-be` to focus on one check. List IDs with `proofread --capabilities`. The possessive style prompt assumes an apostrophe alone after names ending in *s*. Treat this convention as a review preference.

Screening uses balanced windows of roughly 500 words. The CLI rereads each scene for every group, hides formatting tags and skips image directives. A fresh request reviews each flagged paragraph with nearby context. It can return **one** short quote per paragraph or clear the flag. A quote must occur exactly once inside the target paragraph. If the quote fails this check, the verifier gets one more attempt without neighboring text. Oversized screening windows are split. A flagged paragraph that cannot fit verification or still lacks unique evidence remains unresolved.

## Save settings on this machine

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

## Inspect or resume a run

The CLI prints a run ID and a report path to stderr before starting the worker. Use `--json` for a single JSON report on stdout. The separate compiler NDJSON protocol does not carry proofreading results.

```sh
# With the machine settings above, from the book root
rustaaja-cli proofread --active-only
rustaaja-cli proofread --status RUN_ID
rustaaja-cli proofread --status RUN_ID --json
rustaaja-cli proofread --active-only --resume RUN_ID
```

Replace `RUN_ID` with the printed ID. To resume, repeat the original selection, check and model options. The CLI checkpoints after each screening window and verified or unresolved paragraph. It retries one failed worker request in a fresh process per invocation. An interrupted request may be repeated. A changed selection, source revision, markup configuration or model installation requires a fresh run. The status command reads the last checkpoint without running inference.

A completed sweep exits 0 even with findings. A worker failure before screening exits 1. Invalid arguments or setup errors exit 2. A partial run exits 3. Inspect the report for remaining work. An empty list of quotes in a partial run says nothing about unexamined text. A successful status lookup only means the report was readable.

Reports live under `$XDG_STATE_HOME/rustaaja/proofreading/RUN_ID/report.json` (normally `~/.local/state/rustaaja/proofreading/`). They contain private file paths, short evidence, source revisions, progress and settings. Delete the run directory when no longer needed. Each finding uses a one-based line and Unicode column and a zero-based, end-exclusive UTF-8 byte range in the original file. A range can cross markup tags. Paragraph and screening group indices in JSON are zero-based. Screening groups identify what triggered review. They do not establish the diagnosis.

This first version performs one sweep and one verification stage. It has no scheduled overnight mode, automatic memory tuning, independent second reader or GUI report. See the [remaining work](../architecture/tasks/proofreading/06_PROOFREAD_CLI.md).
