# Local crash reports and unsaved edit recovery

**Future task.** Start after [PR-07](proofreading/07_REPORT_UI.md) is implemented and accepted. Support both standard and llama.cpp-enabled installations.

## Diagnostics and privacy

- [ ] Record local GUI and CLI crash reports with version, revision, OS, applicable Qt version, signal or panic category and a stack trace where available. Distinguish application crashes from child process failures and cancellations.
- [ ] Package matching debug symbols separately for each release. Document how to resolve stack frames against the exact build.
- [ ] Exclude manuscript text, project paths, command arguments, raw panic messages and recovery data from ordinary reports. Provide a preview and manual export. Never send reports or telemetry automatically.
- [ ] Keep application-managed memory dumps local and opt-in. Warn that dumps may contain unpublished material. Document how OS-managed core dumps differ and how users can locate and delete them.

## Recovery

- [ ] Keep private, atomic recovery snapshots of unsaved edits separate from reports, project files and normal autosave. Define snapshot frequency, retention, cleanup and failure handling.
- [ ] On next launch, identify interrupted sessions and offer to review, restore or discard recoverable edits. Isolate concurrent project windows. Restore edits into unsaved buffers and protect newer, moved or deleted disk files from silent overwrite.
- [ ] Document storage locations, recovery limits and manual cleanup. Keep report sharing separate from recovery.

## Acceptance

- [ ] Force controlled GUI and CLI failures with synthetic fixtures. Verify the next-launch notice, matching release symbols and useful diagnostics without a core dump. Confirm ordinary exits and cancellations produce no false crash notices.
- [ ] Check exported reports for seeded private text and identifying paths. Verify no automatic transmission and no application-managed dumps by default.
- [ ] Test multiple dirty documents, concurrent projects, external edits, interrupted snapshot writes, damaged snapshots and unavailable storage. Verify normal saves and deliberate discards clear obsolete recovery data.
