# PR-07 — Optional report viewer and release checks

**Requires** PR-06.

- [ ] Include the report UI only when advanced proofreading is explicitly enabled. Detect CLI capability and handle a standard CLI gracefully. Opening a report must work offline without loading a model or starting inference.
- [ ] Show the morning report with run status and coverage first. Group findings in reading order, separate uncertain results and clearly identify unexamined or stale passages. Support filtering by check and jumping to verified source locations.
- [ ] Verify the saved revision against the open buffer before navigation. Never apply corrections or mark validation or publication as failed because of findings.
- [ ] Exercise empty, complete, partial, interrupted, malformed and stale reports. Test navigation through inline styling and Unicode. Confirm that opening, saving and exporting never launch the worker.
- [ ] Repeat the default and opt-in build, test and package checks from PR-05. Confirm ordinary installations have no inference dependency, setup prompt or advanced controls. Verify enabled installations still work without a runtime or model.
- [ ] Document installation choices, privacy, resource limits, reporting and measured limitations. Record acceptance evidence for both configurations.
