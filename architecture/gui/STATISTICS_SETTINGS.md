# Statistics, settings and theme

## Word counting

Local live counts from current revision visible prose; match actual CLI Unicode segmentation algorithm as closely as possible using maintained Unicode library/Qt boundary finder verified against CLI fixtures. Ignore semantic tags, attributes, image placeholders/captions and generated headings. Preserve decoded literal escapes (literal words counted), combine adjacent spans across style boundaries; before typography transforms. Raw scene mode counts valid semantic prose when parse succeeds; if malformed show "approx." or unknown rather than count hidden markup as authoritative. Count UTF-8 text under **Other files** as plain text; unsupported files human-readable byte size (KiB/MiB). Current editor footer "500 of 2 500 words selected" when selection; otherwise total. Count selection only visible prose; no markup bytes.
Tree multi-select: union of effectively active registered scene leaves under selected parts/chapters/scenes, backmatter where appropriate, dedup by path even parent+child; exclude disabled descendants and unregistered; explicitly selected disabled scene count can show own disabled word count separately, not active export total. Build dialog counts only selected active narrative leaves for partial; full count show narrative and if relevant backmatter/dedication separately. Cache per-path count by buffer/disk revision; recompute dirty current scene debounced, lazy scan nonloaded files asynchronously, no full project read per click and no CLI per keystroke. If pending/unknown show partial/pending not false exact total; invalid scene count unknown and validation still blocks. Authoritative saved whole-manuscript stats via CLI stats --by-scene as audited. Test parent+child, repeated selections, stale updates, unsaved edits, disabled and full/partial selection.

The left status label sums visible prose for all regular `.txt` files under `manuscript/`, regardless of registration or build flags. Exclude dedication and back matter. Use the same background cache as the tree selection, preferring current editor revisions. The center shows document or selection words and the signed daily change. Equal stretch on the outer sections keeps it centered. The right section shows cursor position before project time.

Cursor position uses the same one-based source lines as Go to line. The formatted projection indexes newline byte offsets including hidden block delimiters so cursor motion can look up the line without rescanning the file. The one-based column counts Unicode code points in the current editor paragraph, ignoring soft wraps. Progress is the current source line divided by the total line count, rounded down to a whole percent.

## Daily net words

Track local edits per project using the system calendar date. Positive changes add words and negative changes remove them. Include registered scenes (active or disabled), back matter and dedication. Exclude Other files, markup-only edits, moves, build flags, external reloads and imports. Permanent deletion of a registered scene subtracts its words. Undo and redo count on the day they occur. Invalid markup retains the last known change and marks the result approximate.

Combine saved changes for the current date with pending edits in open buffers. At a local date change, reset the saved change, snapshot each buffer's pending contribution and end typing coalescence before accepting more edits. Subtract that snapshot when counting or committing the buffer. This prevents a save after midnight from crediting yesterday's work. Discarding a buffer removes its pending contribution. Persist only saved changes with the project timer. Older timer-only files start with no recorded words for today.

## Project open time

Project time starts when a book opens and includes idle and minimized time. Each project has one writer. The [timer](../../gui/src/project/time.cpp) uses QElapsedTimer to measure time since the last successful checkpoint. The project stores the accumulated time and daily word change in `.rustaaja-gui/stats.toml`.

```toml
version = 1
total_open_ms = 513420000
word_date = "2026-12-27"
net_words = 257
approximate = false
```
The GUI saves the nonnegative millisecond total and signed daily change atomically every two minutes and on normal close. Failed writes leave the elapsed time available for the next checkpoint. A missing file starts at zero. The GUI preserves an invalid file and asks the user to repair it.

New projects ignore `/.rustaaja-gui/stats.toml` in Git. Other GUI metadata, including tree labels, style highlights and learned words, can travel with the book. Compiler exports ignore GUI preferences.

## Preferences

QSettings stores the CLI path, theme, editor preferences, zoom, autosave interval, undo limits and window layout. The recent project list lives in a separate local JSON file. The default autosave interval is 120 seconds. Undo defaults to 10,000 steps and an approximate 256 MiB budget. See the [settings implementation](../../gui/src/app/settings.cpp).

## Theme

The built-in themes are Green on black (default), Amber on black, Light and Dark. The editor uses Sitka Text when installed and falls back to a monospaced font. Theme and font choices affect only the desktop interface. [Live spelling](../../gui/README.md#spelling) marks unknown words with a red wavy underline in formatted text.

## Style highlights

The project-local `.rustaaja-gui/colors.toml` maps each tag to a hex colour string at the default 70% opacity, or a table with integer `opacity` (0–100) and optional `color` (`#RRGGBB`). Omitting the colour keeps theme adaptation when only the opacity changes. Missing tags use the theme colour and default opacity. The style dialog shows the resolved colour even when no override exists.

Composite the highlight against the editor page once for both the paragraph fill and character background. This keeps the colour consistent where the two overlap. The swatch shows the base colour and the preview shows the blended result. Export profiles and manuscript text are independent of these settings.
