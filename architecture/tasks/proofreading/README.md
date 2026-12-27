# Proofreading roadmap

**PR-01–03** are complete. **PR-04** is ready for review. The remaining tasks cover optional local inference. Follow the [proofreading design](../../PROOFREADING.md) and [repository architecture](../../README.md). The first four tasks deliver usable live spelling independently of advanced proofreading.

| Done | Task | Deliverable | Requires |
| --- | --- | --- | --- |
| [x] | [PR-01](01_HUNSPELL.md) | Hunspell integration and default English dictionary | None |
| [x] | [PR-02](02_LIVE_SPELLING.md) | Background checks and editor underlines | PR-01 |
| [x] | [PR-03](03_DICTIONARIES.md) | Project dictionary, ignore actions and options | PR-02 |
| [ ] | [PR-04](04_SPELLING_ACCEPTANCE.md) | Responsiveness, compatibility and packaging tests | PR-03 |
| [ ] | [PR-05](05_LOCAL_INFERENCE.md) | Optional build boundary and local llama.cpp feasibility | PR-04 |
| [ ] | [PR-06](06_PROOFREAD_CLI.md) | Explicit CLI checks, overnight supervision and reports | PR-05 |
| [ ] | [PR-07](07_REPORT_UI.md) | Optional GUI report and end-to-end acceptance | PR-06 |

## Delivery rules

- Keep manuscript data read-only during checks. Never apply corrections, generate replacement prose, transmit text or let findings affect compiler validation or exports.
- The default GUI and CLI include **no LLM feature**. Advanced work uses only llama.cpp and local GGUF files. Normal builds, packages, tests and user workflows remain independent of inference. Keep PR-01–04 available in both configurations.
- Document changes to dependencies and licenses. Confirm new public interfaces before implementation. Follow repository versioning rules.
- For each task, record the implementation, tests, versions, results and any skipped checks with reasons. Use short original fixtures. Keep private evaluation material, reports and model files outside the repository. Mark a task complete after acceptance.
