# Local crash diagnostics

Rustaaja opens pending GUI and CLI reports together at the next GUI startup. You can also use **Help → Crash diagnostics** to see pending and reviewed reports. Select a report to see the failure type and the best available source location. The arrow shows the corresponding line in the program's bundled source code.

- **Later** or closing the window leaves outstanding reports pending.
- **Mark reviewed** keeps the report and stops the startup reminder for it.
- **Delete** permanently removes the selected local report after confirmation.

## Sharing a report

Review the text first. **Copy report** copies the summary and any displayed Rustaaja source code, including line numbers and the arrow marking the crash location. The copied source is fenced for Markdown so you can paste the report directly into GitHub. **Open GitHub issue** opens the repository's crash template in your browser. The link carries no diagnostic data. Paste the report, add steps to reproduce the problem and submit it yourself. A public issue is visible to others. Keep private paths, unpublished text and memory dumps out of it.

No report is sent automatically. Diagnostics work offline. Rustaaja stores one small text record per crash in `$XDG_STATE_HOME/rustaaja/crashes/`, normally `~/.local/state/rustaaja/crashes/`. Records remain there until deleted. With the application closed you can remove individual `.pending` and `.reviewed` files manually.

A record contains the component, version, revision when known, executable build ID, Linux kernel version, GUI Qt version, time and failure type. A Rust panic can include a source file and line. A native fault can include an offset inside the executable. Rustaaja excludes manuscript text, project paths, command arguments, panic messages and memory dumps. Linux may have its own core dump service. Rustaaja requests that Linux suppress core dumps on handled fatal signals and never collects system dumps.

## Testing

**Save your work first.** The GUI test deliberately terminates the current Rustaaja process. There is no unsaved edit recovery.

1. Run `rustaaja-cli --test-crash` alone. This triggers a Rust panic and exits with status 101 in the supplied build.
2. Start Rustaaja, inspect the CLI report and mark it reviewed.
3. Choose **Help → Crash diagnostics → Trigger test crash…**, confirm, then reopen Rustaaja to inspect the native fault.

## Limits

Keep the package's `debug/` directory alongside `bin/`. On Debian, install `binutils` for offline lookup with `/usr/bin/readelf` and `/usr/bin/addr2line`. For the CLI source excerpt, use the matching CLI beside the GUI. A different build, missing symbols, a fault inside a system library or an optimized instruction can leave the exact source line unavailable. Native instruction offsets are supported on Linux x86-64 and AArch64.

A sudden power loss, forced kill, unavailable private state directory or crash before startup completes can leave no report. Normal validation failures, cancelled commands and child process failures do not count as crashes of the calling application.
