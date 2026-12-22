# CLI-04 protocol suitability

**Decision pending author review.** Keep NDJSON v1 and the current flags. The GUI can use whole-validation status, client-side revision tracking and a private Linux process group. No per-scene event, cancellation command, selector file, socket or compiler change is needed for the planned client.

The author accepted [CLI-03](cli-03-whitespace.md) and approved this [audit](../../../tasks/gui/CLI_04_PROTOCOL.md). The tested compiler was `rustaaja-cli 0.1.0` at `6f2cf32d8a00df5568613a8eb88fa60a0af7a9b9`. See the [client contract](../CLI_CLIENT.md) and [protocol samples](../../NDJSON_PROTOCOL.md#synthetic-replay-streams).

## Stream and exit checks

The [replay regression](../../../tests/integration.rs) compares five complete synthetic captures with live invocations, including all 80 records. JSON object order is immaterial. The captures document this producer revision. Compatible consumers still ignore extra fields and unfamiliar event types after checking their envelopes.

- The tree preserves registered order. A disabled chapter reports false for both settings. Its string scene reports enabled true and effective_enabled false. Only the explicit setting produces I0102. The unregistered file yields one excluded event and one I0101. The terminal info count is two.
- The structure summary counts three registered scenes. Scene statistics contain two active rows and four words. Only active content contributes.
- A strict validation warning after two multibyte characters points to bytes 6–16 and scalar columns 3–13, with exclusive ends. The parse phase fails, the validate phase still runs and the operation exits 1 with one warning and zero errors.
- Observed exits were 0 for success, 1 for invalid content or strict warnings, 2 for unknown commands or selectors, 3 for a failing validator and 4 for a missing tool, lock or source conflict. Internal error 5 was not forced. Signal termination and inability to launch have no reliable terminal event.

## Validation and freshness

The CLI emits no request identifier, revision or per-scene acknowledgement. Use the job generation, canonical root, saved revisions, profile scope and strict flag held by the client. A successful current whole validation can mark warning-free active scenes green. An incomplete or failed check cannot establish success for silent scenes. Preserve current warnings and errors, keep disabled entries distinct and invalidate stale results. A malformed project still needs local repair access.

A Linux probe limited the stdout pipe to 4 KiB and validated a synthetic scene with 300 whitespace warnings. After reading the first W0202 while the process was running, the probe replaced the file with clean prose. The old run finished successfully with 300 warnings. Fresh strict validation reported zero. The replay test also changes prose between two identical tree results. Tree equality and normal exit alone cannot establish freshness.

## Build, ownership and argument limits

Full ODT returned `build/odt.odt`. A partial selection containing a space and a non-ASCII character returned a different, fingerprinted path and `partial=true`. Selecting every active scene explicitly also remained partial. A malformed active scene outside the excerpt blocked publication. Prior output and ownership bytes stayed unchanged.

[Publication](../../../src/stage.rs) takes a nonblocking build directory lock for staging through installation. While a test validator paused ODT verification, a concurrent build and clean each returned E0603 and exit 4. Read-only validation succeeded. Editing the watched scene and resuming the real validator caused E0603 on that path before installation. The existing output and ownership manifest survived. [Input tracking](../../../src/project/fs.rs) checks device, inode, change time and watched absences. External changes after a check remain possible.

The CLI installs ownership first and renames files individually. A late error can leave a reserved entry or a committed subset. Never treat an artifact event as permission to overwrite an external destination on its own. Check the completed operation, revision and confined artifact before atomic copying.

Here `getconf ARG_MAX` returned 2,097,152. Repeating one valid scene selector 4,096 times produced one partial artifact. A synthetic list of 43,691 distinct path arguments paired with `--scene` failed at launch with E2BIG before any CLI event. These are probes, not portable thresholds. Argument lengths, environment and platform affect the result. Deduplicate and use an equivalent selector kind when possible. Otherwise report the launch failure and retain the selection.

## Cancellation

Each disposable ODT build ran in a new Linux session. A test-only `xmllint` stand-in recorded its PID and paused during verification. The probe checked the session and process group against the CLI PID, used a child subreaper and waited for each child to exit.

| Signal sequence | Observed result |
| --- | --- |
| SIGTERM to CLI alone | CLI exited by signal 15. The validator survived until the probe sent SIGTERM to its private group. |
| SIGTERM to the group | CLI and validator both exited by signal 15. |
| Group SIGTERM with validator ignoring TERM | The CLI exited. The validator survived the grace period and was reaped after group SIGKILL. |

Each cancelled stream stopped at the start of verification without an artifact or terminal record. The prior ODT survived. A leftover staging directory caused clean to refuse with E0603 even after the lock was released. The probe moved each test staging directory aside only after shutdown. Clean then succeeded. Preserve unknown entries for manual review in real projects.

The GUI must verify group ownership and handle escalation after the leader exits. Detached descendants remain a limitation. Testing QProcess containment, stream fragmentation, malformed streams, late callbacks and atomic Save As belongs to the future GUI tests for [G14 and G15](../TESTING.md). This audit exercised the real CLI and Linux processes only.

## Verification

Headless Ubuntu 24.04.5 LTS, Rust and Cargo 1.85.0, Qt 6.4.2 available. All 91 Rust tests passed with zero ignored. The process probes used disposable synthetic projects under `target/cli04` and temporary PATH overrides. No GUI or desktop session was needed.

```sh
cargo build --locked --offline
target/debug/rustaaja-cli --version
for cmd in tree validate stats build; do target/debug/rustaaja-cli "$cmd" --help; done
getconf ARG_MAX
cargo test --offline --locked --test integration cli_v1_replay_streams
cargo fmt --all -- --check
cargo clippy --locked --offline --all-targets -- -D warnings
cargo test --locked --offline
git diff --check
```

The next milestone is [GUI-01 editor feasibility](../../../tasks/gui/01_EDITOR_FEASIBILITY.md), subject to acceptance.
