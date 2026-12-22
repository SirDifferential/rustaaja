# GUI-02 application foundation and CLI client

GUI-01 and CLI-04 accepted. [GUI-02](../../../tasks/gui/02_FOUNDATION.md) is ready for review against G14. The [desktop preview](../../../gui/README.md) performs a read-only tree check. It counts enabled scenes including back matter. The editor experiment remains separate.

## Build decisions

CMake generates version metadata from project version 0.1.0 and the short source revision at configure time. Reconfigure after changing commits. An archive build accepts a hexadecimal `-DRUSTAAJA_REVISION=...` or displays `unknown`. The application never runs Git. Qt Widgets provides the window, Qt Core provides the standalone client library and Qt Test drives the fixtures. The system toml++ package supplies a C++20-compatible parser with source locations. Only the starter manifest test needs TOML at this stage. No compiler, file format or protocol changes.

## Client contract

- Create one [CliClient](../../../gui/src/cli/client.h) per project. Pass a root, command arguments beginning with the subcommand and the saved input revision. Place the build target directly after `build`. Use a separate argument for each selector and value. The client supplies the global flags. A busy client returns zero. Each accepted request returns a generation and completes asynchronously with a result carrying that generation and request.
- Execute the configured absolute executable or search beside the application and on PATH. Use QProcess with separate pipes, closed input and explicit arguments. Run `--format ndjson --project ROOT COMMAND ...` in the canonical root. For creation use `--format ndjson init DESTINATION` in the canonical parent. The application probes compatibility through the tree response and requires both enabled flags.
- Buffer stdout to LF, strip an optional CR and validate UTF-8 before parsing each JSON object. Reject lines over 1 MiB, streams over 32 MiB and more than 100,000 records. Drain stderr separately and retain its first 64 KiB with a truncation flag. These are client resource limits.
- Follow [NDJSON v1](../../NDJSON_PROTOCOL.md). Require sequential envelopes starting at 1, matching command, start, paired phases, required event fields, diagnostic counts, one final terminal record and matching normal exit. Unknown events consume a sequence number. Ignore additional fields. Preserve diagnostics for a coherent compiler rejection. A crash, incomplete output or protocol error cannot succeed.
- Emit phase names with their generation. Call `invalidate()` on relevant input changes and check generation and revision again before displaying results. File watching belongs to later work. Cancellation and invalidation suppress pending results. On Linux the client creates a private session, verifies its leader and adopts orphaned helpers as a child subreaper. Send SIGTERM to the group, escalate after 400 ms and poll adopted children for up to another three seconds after the grace period. A cleanup error requires inspection before further writes. Detached helpers can escape the group.
- Keep artifacts private until publication, terminal success and normal zero exit agree. Check cardinality, target, profile, partial flag and a direct, nonempty regular file of the correct type in `build/`. Reject traversal, symlinks and hard links. Save As and copy-time checks belong to the build dialog. The client never copies or removes files itself.

## Verification

Ubuntu 24.04.5 x86-64, source revision `7477e7f029c3`, rustaaja-cli 0.1.0, GCC 13.3.0, CMake 3.28.3, Ninja 1.11.1, Qt 6.4.2, toml++ 3.4.0 and clang-format 18.1.3. From the repository root with the ODT dependencies installed, all commands passed.

```bash
cargo build --offline --locked
cmake -S gui -B target/gui02/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic -Werror"
cmake --build target/gui02/build -j 3
ctest --test-dir target/gui02/build --repeat until-fail:5 --output-on-failure
clang-format --dry-run --Werror -style='{BasedOnStyle: LLVM, IndentWidth: 4, ColumnLimit: 100}' \
  gui/src/*.cpp gui/src/cli/*.{cpp,h} gui/tests/*.cpp
cmake -S gui -B target/gui02/san -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
cmake --build target/gui02/san -j 3
ctest --test-dir target/gui02/san --output-on-failure
with-headless-wayland target/gui02/build/rustaaja --version
```

Both CTest targets passed in all five release runs and under AddressSanitizer and UndefinedBehaviorSanitizer. The version check uses Qt offscreen. The display-independent Qt Test suite passed eight cases plus setup and teardown.

- Replayed all five CLI-04 streams byte by byte, including strict failure and partial publication. Rejected a tree missing inherited enabled state.
- The [fake compiler](../../../gui/tests/fake.cpp) split a UTF-8 scalar across writes, emitted CRLF, extra fields, an unknown event and 800 KiB of stderr. Checked literal arguments, missing executable, invalid encoding, oversized lines, malformed or incomplete JSON, sequence, command, project, version, phase, diagnostic, terminal and exit inconsistencies and a crash after a successful terminal.
- Tested invalidation during delivery, immediate cancellation, a later generation and a SIGTERM-resistant helper surviving its leader. Confirmed the helper PID disappeared. Unsafe, missing, duplicate and mismatched artifacts and a late publication error yielded no usable artifact. The existing external file remained unchanged.
- The real CLI initialized a temporary Unicode path, read the tree, counted scenes, validated strictly, built a partial ODT with schema validation, cleaned output and rejected invalid UTF-8. No Rust amendments, so the Rust regression suite was outside this run.
- Launched the preview on the public example under headless Weston with PATH discovery and under Xvfb with an explicit compiler path. Inspected the X11 window showing 60 of 60 registered scenes enabled. Real desktop interaction and mixed-DPI acceptance remain untested in the container.

Await author acceptance before [GUI-03](../../../tasks/gui/03_WINDOWS_THEME.md).
