# PR-02 — Live spelling in the formatted editor

**Requires** PR-01. Read the [editor contract](../../gui/EDITOR.md).

- [ ] Always check visible prose in the open formatted `.txt` editor. Exclude raw mode, configuration, previews, the tree and every other widget. Clear decorations on mode or document changes.
- [ ] Use the semantic projection to map Unicode words to display ranges. Join words split by inline styles. Handle straight and curly apostrophes, contractions, possessives, hyphens, combining marks and non-BMP characters. Skip markup, directives, image metadata and numbers.
- [ ] Own Hunspell in a background worker. Start with a 150 ms debounce. Prioritize visible paragraphs, recheck changed ranges and affected neighbors, and cache positive and negative results. Bound the queue and cache. Discard results from obsolete document, revision or dictionary generations.
- [ ] Draw red wave underlines as temporary decorations. Avoid flicker while typing a word or composing with an input method. Recheck on completion or cursor departure.

## Acceptance

- [ ] Test typing, paste, undo, redo, formatting, wrap, zoom, switching documents and stale replies. Verify highlights, nested style cues and selection remain usable.
- [ ] Verify checks never change source bytes, undo history, dirty state, word counts or exports. Simulate a slow worker and confirm editing continues.
