# PR-05 chapter 8 screening and verification

**One forward sweep found all five edited sentences in all four configurations.** Screening alone left many unrelated flags. A separate review of intact paragraphs narrowed 43 flagged lines to eight candidates, including exact evidence for all five edits. These results apply to the author's locally altered copy of the public example, not to the clean checkout.

## Test design

- Used the author's chapter 8, part one of the public example. Scene 01 had five edited lines (51, 75, 77, 87 and 89). Scene 02 was unchanged and designated a clean control. The installed `rustaaja-cli stats --by-scene` counted 3,138 and 622 words. Neither the screening nor verification prompts included the answers, line numbers or control status.
- Reused [experiment F](05_OPTIMIZATION.md) with numbered text units and six independent groups. One sweep reads forward, the other requests reverse inspection. The temporary harness stripped the example's emphasis and epigraph tags, retained source line mappings and split at sentence boundaries. A question and its thought attribution could end up in separate units. There were 227 units in scene 01 and 45 in scene 02.
- Balanced windows within each scene by whitespace word count and kept units intact. The 250 target produced 13 windows of 233–253 words and two of 306–313. The 500 target produced six windows of 520–525 and one of 619. No cross-scene input. Each request used fresh context, no prompt reuse, 2,048 tokens, output budget 384, batch and microbatch 128, temperature 0.1 and seeds 42 and 43.
- Same RTX 3070, eight CPU threads, 30 GiB sandbox and llama.cpp 7b923e6 as the previous trials. Gemma 4 26B-A4B IT UD-Q4_K_M used automatic fitting with 25 layers partly on CPU. Gemma 4 31B IT Q4_K_M offloaded 16 layers. The temporary harness used offline servers on private Unix sockets. All 528 screening requests returned valid in-range IDs or zero with normal stops. The largest prompt was 1,086 tokens.
- Count a screening hit only if the specific edited unit was selected. A selected sentence can still be attributed to an incorrect group. Compare exact evidence separately below.

## Screening

Times are summed request durations for both sweeps and both scenes, excluding model startup and verification. Counts merge repeated flags by source position. Other lines in scene 01 are unlabelled. Count every flagged line in scene 02 against the clean-control expectation.

| Model | Target words | Time | Edited units forward | Edited units reverse | Scene 01 flagged units / lines | Scene 02 flagged units / lines | Scene 02 line numbers |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| 26B | 250 | 573.1 s | 5/5 | 4/5 | 32 / 27 | 5 / 4 | 7, 19, 21, 25 |
| 26B | 500 | 482.4 s | 5/5 | 5/5 | 32 / 27 | 4 / 2 | 11, 25 |
| 31B | 250 | 1,425.2 s | 5/5 | 5/5 | 20 / 17 | 7 / 4 | 11, 19, 21, 25 |
| 31B | 500 | 1,184.7 s | 5/5 | 5/5 | 18 / 14 | 8 / 4 | 11, 19, 21, 25 |

The smaller-window reverse sweep missed the competing verbs on line 75 with 26B. Even when 26B selected that sentence it assigned it to omissions or punctuation. The 31B repetition group captured it. Both models produced punctuation flags around dialogue and thoughts. A reverse sweep can repeat the same false alarm, so agreement alone is insufficient.

## Independent verification

Combined all four candidate sets by scene and source line. A new 31B process reviewed the 43 distinct flagged paragraphs in shuffled order with temperature zero and a 64-token output budget. Each request saw the intact target with markup removed and one adjacent text unit on each side when available. It received no original flags, categories or model decisions. The verifier returned zero or one short exact quotation of the clearest mechanical error. Only unique matches in the target were eligible.

- The verifier cleared 33 lines and returned eight unique target matches. Two quotes came from the adjacent context of scene 01 lines 49 and 73. Both were rejected and cleared on one retry each without context. Review took 231.6 seconds plus 10.5 seconds of retries.
- Scene 01 retained all five edits. Line 51 showed the missing verb, 75 competing verbs, 77 the extra apostrophe, 87 the doubled article and 89 conflicting determiners. The other candidates were lines 13 and 163. These additional flags require author judgement.
- Scene 02 retained only line 11, a possible number mismatch with an ambiguous antecedent. Treat it as a control flag. The other four control lines cleared. One retained control line across the pooled runs is not a general false-positive rate.
- Every edited line contained just one planted error. This one-quote verifier does not test recovery of multiple errors within the same paragraph. A production verifier should map each candidate to its actual span, allow several independent findings and never accept a neighboring quote as evidence for the target.

## Estimated cost of one sweep plus verification

For each configuration, sum the measured forward sweep and the subset of measured verifier requests and retries belonging to its candidates. The verifier ran once across the union. These are reconstructed costs, excluding model swaps, startup and checkpointing. Projections assume the same error density, chapter structure and hardware.

| Screening model | Target words | Forward scan | 31B verification | Total | Hours per 100k words | Edited targets retained | Additional lines in scene 01 / 02 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 26B | 250 | 287.2 s | 148.3 s | 435.5 s | 3.22 | 5/5 | 2 / 0 |
| 26B | 500 | 241.8 s | 151.6 s | 393.4 s | 2.91 | 5/5 | 1 / 1 |
| 31B | 250 | 712.3 s | 105.3 s | 817.6 s | 6.04 | 5/5 | 0 / 1 |
| 31B | 500 | 593.9 s | 93.8 s | 687.7 s | 5.08 | 5/5 | 0 / 1 |

Start further trials around 500 words with 31B screening and a fresh 31B review for fewer unrelated flags, or 26B screening followed by a single switch to 31B for throughput. Spend the remaining budget on independent checks of unflagged passages. The single control scene is too small to select production defaults.

All 573 requests completed without a timeout, truncation or crash. SHA-256 checks confirmed both sources were unchanged. The author's local edits remain in place. No production code, project settings or test manuscript copies were committed.
