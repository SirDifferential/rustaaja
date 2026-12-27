# Statistics, settings and theme

## Word counting

Local live counts from current revision visible prose; match actual CLI Unicode segmentation algorithm as closely as possible using maintained Unicode library/Qt boundary finder verified against CLI fixtures. Ignore semantic tags, attributes, image placeholders/captions and generated headings. Preserve decoded literal escapes (literal words counted), combine adjacent spans across style boundaries; before typography transforms. Raw scene mode counts valid semantic prose when parse succeeds; if malformed show "approx." or unknown rather than count hidden markup as authoritative. Count UTF-8 text under **Other files** as plain text; unsupported files human-readable byte size (KiB/MiB). Current editor footer "500 of 2,500 words selected" when selection; otherwise total. Count selection only visible prose; no markup bytes.
Tree multi-select: union of effectively active registered scene leaves under selected parts/chapters/scenes, backmatter where appropriate, dedup by path even parent+child; exclude disabled descendants and unregistered; explicitly selected disabled scene count can show own disabled word count separately, not active export total. Build dialog counts only selected active narrative leaves for partial; full count show narrative and if relevant backmatter/dedication separately. Cache per-path count by buffer/disk revision; recompute dirty current scene debounced, lazy scan nonloaded files asynchronously, no full project read per click and no CLI per keystroke. If pending/unknown show partial/pending not false exact total; invalid scene count unknown and validation still blocks. Authoritative saved whole-manuscript stats via CLI stats --by-scene as audited. Test parent+child, repeated selections, stale updates, unsaved edits, disabled and full/partial selection.

The left status label sums visible prose for all regular `.txt` files under `manuscript/`, regardless of registration or build flags. Exclude dedication and back matter. Use the same background cache as the tree selection, preferring current editor revisions. The center shows document or selection words and the signed daily change. Equal stretch on the outer labels keeps it centered. The right label shows project time.

## Daily net words

Track local edits per project using the system calendar date. Positive changes add words and negative changes remove them. Include registered scenes (active or disabled), back matter and dedication. Exclude Other files, markup-only edits, moves, build flags, external reloads and imports. Permanent deletion of a registered scene subtracts its words. Undo and redo count on the day they occur. Invalid markup retains the last known change and marks the result approximate.

Combine saved changes for the current date with pending edits in open buffers. At a local date change, reset the saved change, snapshot each buffer's pending contribution and end typing coalescence before accepting more edits. Subtract that snapshot when counting or committing the buffer. This prevents a save after midnight from crediting yesterday's work. Discarding a buffer removes its pending contribution. Persist only saved changes with the project timer. Older timer-only files start with no recorded words for today.

## Project open time

Track total elapsed project-open time (including idle/minimized, not actual focused writing effort; start only once project opened). One process per canonical root avoids duplicate count. Monotonic elapsed timer, not wall-clock subtraction; system suspend treatment follows platform monotonic timer (document choice; prefer exclude suspension). Store project-local .rustaaja-gui/stats.toml:
```toml
version = 1
total_open_ms = 513420000
word_date = "2026-12-27"
net_words = 257
approximate = false
```
Nonnegative integer 64-bit, atomic save periodically (default every 120 seconds, also normal close). Store accumulated committed total plus elapsed since last checkpoint; advance in-memory checkpoint only after successful write (avoid double-count). If failure show warning and retry next checkpoint, preserve accrued runtime. No source dirty asterisk solely for stats. Crash can lose elapsed since last successful checkpoint, no recovery journal. Read corrupted/missing stats: missing starts zero, corrupted warn and don't overwrite until user explicitly resets or repairs. Project-local means follows folder when copied; not cross-machine concurrent sync, no telemetry, no detailed session log. .rustaaja-gui/ ignored locally (recommend append pattern to .gitignore during init or document manual addition for existing project; no automatic git command). User may choose to version stats intentionally; compiler ignores directory. Status human h/m, tooltip days/total exact. Reset stats optional explicit confirm, not required. Do not count app startup when no project open.

## Preferences

QSettings or maintained typed settings; global local recent projects list (dedup roots, clear), CLI binary path, theme selection, autosave seconds default 120 (positive configurable; do not disable silently), undo max steps default 10000 and proposed global approximate undo budget 256 MiB, editor font/size/gutter/justify/wrap, geometry and splitter. Per-project local state (paths, tree expansion, cursor/scroll, theme tag colours) in .rustaaja-gui/ or settings keyed by canonical root; no publisher metadata/export changes. Use atomic local writes and modest concurrency coordination for independent instances; avoid global lock preventing independent projects. Invalid preference use documented safe default and warn; no schema migration of manuscript. GUI stats/theme file not active manuscript or compiler input. Title asterisk dirty actual author source/config only.

## Theme

Green on black (default) and Amber on black retain their original palettes. Light uses warm off-white surfaces and dark text. Dark uses a black editor and near-black panels. The scheme is stored in local preferences. If no scheme is stored, the previous amber preference still applies. Native OS dialogs and decorations may reflect the desktop theme. Sitka Text selected if installed; no bundle/licensing assumption; if missing explicit configured fallback OS serif/monospace as appropriate, notify once and allow selection. Fonts/sizes in GUI preferences only, no impact export. Palette/QSS for surrounding widgets + typed theme for editor colours, tag overlays, selection, diagnostics (red error, yellow warning, green success, neutral stale, future red wavy spellchecking). Default colors in examples/gui/theme.toml illustrative, customizable. Qt scalable icons, native high-DPI support, contrast test. No Scrivener theme needed. Future spelling dictionary/language/local custom words and next active manuscript misspelling navigation only after release; do not implement now.

## Style highlights

The project-local `.rustaaja-gui/colors.toml` maps each tag to a hex colour string at the default 70% opacity, or a table with integer `opacity` (0–100) and optional `color` (`#RRGGBB`). Omitting the colour keeps theme adaptation when only the opacity changes. Missing tags use the theme colour and default opacity. The style dialog shows the resolved colour even when no override exists.

Composite the highlight against the editor page once for both the paragraph fill and character background. This keeps the colour consistent where the two overlap. The swatch shows the base colour and the preview shows the blended result. Export profiles and manuscript text are independent of these settings.
