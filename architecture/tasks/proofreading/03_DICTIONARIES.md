# PR-03 — Project words and proofreading options

**Requires** PR-02.

- [ ] Right-click a flagged word to offer **Ignore word** and **Add to dictionary** above the ordinary editing actions. Target the word under the pointer. Never show suggested replacements.
- [ ] Ignore matching occurrences for this project until its window closes. Add learned words only to the project’s sorted, deduplicated UTF-8 `.rustaaja-gui/dictionary.txt`, one entry per line. Allow authors to version this file. Leave system dictionaries untouched.
- [ ] Add **File → Options → Proofreading** for the current project. Include dictionary selection and browsing, searchable learned words, add, remove selected and clear temporary ignores. Persist portable dictionary identifiers in `.rustaaja-gui/proofreading.toml` and custom paths in local preferences.
- [ ] Define matching for case, curly apostrophes and possessives. Preserve original spelling for display. Invalidate affected cached results immediately on changes. Use safe atomic writes and detect concurrent changes.

## Acceptance

- [ ] Verify ignores expire on reopen, learned words survive restarts, removal restores flags, and two projects with different dictionaries remain independent.
- [ ] Test read-only projects, failed saves, cancelled options and missing custom dictionaries. Verify the default build and CLI exports work without project dictionary files.
