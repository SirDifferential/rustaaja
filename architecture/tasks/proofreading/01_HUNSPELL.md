# PR-01 — Hunspell and dictionary discovery

**Requires** none. Read the [live spelling design](../../PROOFREADING.md#two-independent-tools).

- [ ] Integrate the Hunspell library into the Qt GUI. Expose a narrow word lookup operation. Never request suggestions or launch a process per word.
- [ ] Supply a usable US English default. Verify redistribution rights, attribution and notices for the library and dictionary. Document the required system dictionary package if bundling is unsuitable.
- [ ] Enumerate installed dictionaries and support a manually selected matching `.aff` and `.dic` pair. Handle encodings explicitly. Keep machine-specific paths outside the book.
- [ ] Update CMake, Linux dependency instructions, sandbox build instructions and deployment checks. Keep CLI-only builds independent of Hunspell.

## Acceptance

- [ ] Test known words and misspellings, dictionary switching, missing or mismatched files and unsupported encodings. Never report every word as misspelled when initialization fails.
- [ ] Verify a clean Linux install finds English without manual configuration. Confirm no inference tooling is required.
